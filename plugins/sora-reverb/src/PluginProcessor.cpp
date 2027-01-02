#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "Weathers.h"

#include <cmath>
#include <limits>

namespace
{
using namespace sora;

const char* const editorWidthAttr = "editorWidth";
const char* const editorHeightAttr = "editorHeight";
const char* const weatherAttr = "weather";
const char* const weatherModifiedAttr = "weatherModified";

/** 画面の縦横比 (エディターの設計の大きさ 900 × 580。Issue #48 の画面の案) */
constexpr double editorAspect = 900.0 / 580.0;

int clampEditorWidth (int w)
{
    return juce::jlimit (SoraReverbProcessor::minEditorWidth, SoraReverbProcessor::maxEditorWidth, w);
}

juce::ParameterID pid (const char* id) { return {id, param::version}; }

float finiteOr (float v, float fallback) { return std::isfinite (v) ? v : fallback; }

/** 値の文字の書き方と単位。読むときは、JUCE の既定の読み方が "nan" なども数として読むので、有限でない値を fallback にする */
juce::AudioParameterFloatAttributes withText (std::function<juce::String (float)> toText, juce::String label, float fallback)
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
        .withValueFromStringFunction ([fallback] (const juce::String& text) {
            const float v = text.getFloatValue();
            return std::isfinite (v) ? v : fallback;
        })
        .withLabel (std::move (label));
}

/**
    文字 → 値 (ホストの汎用画面で打ち込んだとき)。表示の書き方 (knobText) の逆: 「Off」は端、「kHz」は 1000 倍、
    「s」の Predelay は 1000 倍 (ms)。読めなければ fallback
*/
float knobFromText (int k, const juce::String& text, float fallback)
{
    const auto t = text.trim().toLowerCase();
    if (t.startsWith ("off"))
    {
        if (k == param::lowCut)
            return param::knobs[param::lowCut].min;
        if (k == param::highCut)
            return param::knobs[param::highCut].max;
    }
    float v = t.getFloatValue();
    if (! std::isfinite (v))
        return fallback;
    if (t.endsWith ("khz"))
        v *= 1000.0f;
    else if (k == param::predelay && t.endsWith ("s") && ! t.endsWith ("ms"))
        v *= 1000.0f;
    return param::clampKnob (k, v);
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (v)) + " %"; }

juce::String knobText (int k, float v)
{
    switch (k)
    {
        case param::predelay: return v < 100.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms";
        case param::decay: return juce::String (v, v < 10.0f ? 2 : 1) + " s";
        case param::lowCut:
            return v <= param::lowCutOffHz ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz";
        case param::highCut:
            return v >= param::highCutOffHz ? juce::String ("Off") : juce::String (v / 1000.0f, 1) + " kHz";
        default: return percentText (v);
    }
}

/** パラメータを変えたときに、新しい値へなめらかに移る時間 (秒) */
constexpr double smoothingSeconds = 0.05;
/** Predelay の時間は、急に変えると音程が大きく揺れるので、ほかより長く移る */
constexpr double predelaySmoothingSeconds = 0.25;
/** 設定を読み直す間隔 (サンプル)。この単位でなめらかな値を進める */
constexpr int chunkSize = 32;
} // namespace

SoraReverbProcessor::SoraReverbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    mixParam = parameters.getRawParameterValue (param::mix);
    xParam = parameters.getRawParameterValue (param::x);
    characterParam = parameters.getRawParameterValue (param::character);
    shapeParam = parameters.getRawParameterValue (param::shape);
    freezeParam = parameters.getRawParameterValue (param::freeze);
    syncParam = parameters.getRawParameterValue (param::predelaySync);
    noteParam = parameters.getRawParameterValue (param::predelayNote);
    for (int k = 0; k < param::numKnobs; ++k)
        knobParams[static_cast<size_t> (k)] = parameters.getRawParameterValue (param::knobs[static_cast<size_t> (k)].id);

    for (int i = 0; i < numWeatherParams; ++i)
        parameters.addParameterListener (weatherParameterId (i), this);

    // 最初に挿したときの天気 (Issue #48)
    applyWeather (findWeather (initialWeatherName));
    editorHeight = juce::roundToInt (defaultEditorWidth / editorAspect);
}

SoraReverbProcessor::~SoraReverbProcessor()
{
    for (int i = 0; i < numWeatherParams; ++i)
        parameters.removeParameterListener (weatherParameterId (i), this);
}

juce::AudioProcessorValueTreeState::ParameterLayout SoraReverbProcessor::createParameterLayout()
{
    using juce::AudioParameterFloat;
    using juce::NormalisableRange;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (pid (param::mix), "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                       param::mixDefault, withText (percentText, "%", param::mixDefault)));
    layout.add (std::make_unique<AudioParameterFloat> (pid (param::x), "X", NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                       param::xDefault, withText (percentText, "%", param::xDefault)));

    juce::StringArray characters, shapes, notes;
    for (auto* n : param::characterNames)
        characters.add (n);
    for (auto* n : param::shapeNames)
        shapes.add (n);
    for (const auto& n : param::notes)
        notes.add (n.label);
    layout.add (std::make_unique<juce::AudioParameterChoice> (pid (param::character), "Character", characters,
                                                              param::characterDefault));
    layout.add (std::make_unique<juce::AudioParameterChoice> (pid (param::shape), "Shape", shapes, param::shapeDefault));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::freeze), "Freeze", false));

    for (int k = 0; k < param::numKnobs; ++k)
    {
        const auto& spec = param::knobs[static_cast<size_t> (k)];
        NormalisableRange<float> range (
            spec.min, spec.max,
            [k] (float, float, float p) { return param::fromProportion (k, p); },
            [k] (float, float, float v) { return param::toProportion (k, v); },
            [k] (float, float, float v) { return param::clampKnob (k, v); });
        const float fallback = spec.defaultValue;
        layout.add (std::make_unique<AudioParameterFloat> (
            pid (spec.id), spec.name, range, spec.defaultValue,
            withText ([k] (float v) { return knobText (k, v); }, spec.unit, spec.defaultValue)
                .withValueFromStringFunction ([k, fallback] (const juce::String& text) { return knobFromText (k, text, fallback); })));

        // Sync のスイッチと音符は、Predelay の直後に並べる
        if (k == param::predelay)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::predelaySync), "Sync", false));
            layout.add (std::make_unique<juce::AudioParameterChoice> (pid (param::predelayNote), "Predelay (synced)", notes,
                                                                      param::noteDefault));
        }
    }
    return layout;
}

// ---- 天気 ----

const char* SoraReverbProcessor::weatherParameterId (int i) noexcept
{
    if (i == 0)
        return param::character;
    if (i == 1)
        return param::shape;
    if (i == 2)
        return param::x;
    return param::knobs[static_cast<size_t> (i - 3)].id;
}

int SoraReverbProcessor::weatherParameterIndex (const juce::String& id) const noexcept
{
    for (int i = 0; i < numWeatherParams; ++i)
        if (id == weatherParameterId (i))
            return i;
    return -1;
}

void SoraReverbProcessor::rememberWeatherValues()
{
    for (int i = 0; i < numWeatherParams; ++i)
        lastWeatherValues[static_cast<size_t> (i)] = parameters.getRawParameterValue (weatherParameterId (i))->load();
}

void SoraReverbProcessor::applyWeather (int index)
{
    if (index < 0 || index >= static_cast<int> (weathers.size()))
        return;
    const auto& w = weathers[static_cast<size_t> (index)];

    ++applyingWeather;
    auto set = [this] (const char* id, float value)
    {
        auto* p = parameters.getParameter (id);
        const float normalised = parameters.getParameterRange (id).convertTo0to1 (value);
        if (std::abs (p->getValue() - normalised) < 1.0e-6f)
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (normalised);
        p->endChangeGesture();
    };
    set (param::character, static_cast<float> (w.character));
    set (param::shape, static_cast<float> (w.shape));
    set (param::x, w.xStart);
    for (int k = 0; k < param::numKnobs; ++k)
        set (param::knobs[static_cast<size_t> (k)].id, w.values[static_cast<size_t> (k)]);
    weather = index;
    weatherModified = false;
    rememberWeatherValues();
    --applyingWeather;
}

void SoraReverbProcessor::parameterChanged (const juce::String& id, float value)
{
    // 天気を選んでいるとき・状態を戻しているときの変化は、いじったことにしない
    if (applyingWeather.load() > 0)
        return;
    const int i = weatherParameterIndex (id);
    if (i < 0)
        return;
    auto& last = lastWeatherValues[static_cast<size_t> (i)];
    if (std::abs (last.load() - value) < 1.0e-5f)
        return;
    last = value;
    weatherModified = true;
}

float SoraReverbProcessor::getEffectiveKnob (int k) const
{
    const float base = knobParams[static_cast<size_t> (k)]->load();
    return effectiveKnob (k, base, xParam->load(), weather.load());
}

// ---- 音の処理 ----

void SoraReverbProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    engine.prepare (sampleRate);
    const double chunkRate = sampleRate / chunkSize;
    for (int k = 0; k < param::numKnobs; ++k)
    {
        auto& s = smoothed[static_cast<size_t> (k)];
        s.reset (chunkRate, smoothingSeconds);
        s.setCurrentAndTargetValue (getEffectiveKnob (k));
    }
    mixSmoothed.reset (sampleRate, smoothingSeconds);
    mixSmoothed.setCurrentAndTargetValue (finiteOr (mixParam->load(), param::mixDefault) * 0.01f);
    predelaySmoothed.reset (chunkRate, predelaySmoothingSeconds);
    // Sync のときの長さはホストのテンポで決まるので、最初の processBlock でその値から始める
    predelayNeedsReset = true;
}

bool SoraReverbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // ステレオ → ステレオと、モノ → ステレオ (Issue #48)
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto& in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

sora::dsp::EngineSettings SoraReverbProcessor::readSettings (double bpm) const
{
    sora::dsp::EngineSettings s;
    s.character = juce::jlimit (0, 2, static_cast<int> (finiteOr (characterParam->load(), 1.0f)));
    s.shape = juce::jlimit (0, 2, static_cast<int> (finiteOr (shapeParam->load(), 0.0f)));
    s.freeze = freezeParam->load() > 0.5f;
    if (syncParam->load() > 0.5f)
        s.predelaySeconds = param::noteSeconds (static_cast<int> (finiteOr (noteParam->load(), 0.0f)), bpm);
    else
        s.predelaySeconds = finiteOr (getEffectiveKnob (param::predelay), 20.0f) * 0.001;
    return s;
}

double SoraReverbProcessor::getTailLengthSeconds() const
{
    // Freeze と Feedback 100 % は鳴り続けるので、いつも「無限」と伝える (ユーザーが決めた。PR #51)。
    // JUCE には尾の長さが変わったことをホストに知らせる手段が無く、ホストが問い合わせたときに返すだけなので、
    // Freeze のあいだだけ無限にしても、問い合わせ直さないホストでは音が切れる
    return std::numeric_limits<double>::infinity();
}

void SoraReverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (buffer.getNumChannels() < 2)
        return;
    // モノ入力は、左右に同じ音を入れる
    if (numIn == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto b = pos->getBpm())
                bpm = *b;

    const auto base = readSettings (bpm);
    for (int k = 0; k < param::numKnobs; ++k)
        smoothed[static_cast<size_t> (k)].setTargetValue (finiteOr (getEffectiveKnob (k), param::knobs[static_cast<size_t> (k)].defaultValue));
    if (predelayNeedsReset)
    {
        predelaySmoothed.setCurrentAndTargetValue (base.predelaySeconds);
        predelayNeedsReset = false;
    }
    else
        predelaySmoothed.setTargetValue (base.predelaySeconds);
    mixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, finiteOr (mixParam->load(), param::mixDefault) * 0.01f));

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);
    float peak = 0.0f;
    for (int start = 0; start < numSamples; start += chunkSize)
    {
        const int n = std::min (chunkSize, numSamples - start);
        auto s = base;
        auto next = [this] (int k) { return smoothed[static_cast<size_t> (k)].getNextValue(); };
        s.predelaySeconds = predelaySmoothed.getNextValue();
        next (param::predelay);
        s.feedback = next (param::feedback) * 0.01f;
        s.size = next (param::size) * 0.01f;
        s.decaySeconds = next (param::decay);
        s.diffusion = next (param::diffusion) * 0.01f;
        s.darkness = next (param::damp) * 0.01f;
        s.motion = next (param::mod) * 0.01f;
        s.shimmer = next (param::shimmer) * 0.01f;
        s.deep = next (param::deep) * 0.01f;
        s.lowCutHz = next (param::lowCut);
        s.highCutHz = next (param::highCut);
        s.lowCutOn = s.lowCutHz > param::lowCutOffHz;
        s.highCutOn = s.highCutHz < param::highCutOffHz;
        engine.update (s, n);

        for (int i = start; i < start + n; ++i)
        {
            const float dryL = left[i], dryR = right[i];
            float wetL = 0.0f, wetR = 0.0f;
            engine.process (dryL, dryR, wetL, wetR);
            // 音量が揃って聞こえる混ぜ方 (equal-power)
            const float m = mixSmoothed.getNextValue();
            const float dryGain = std::cos (m * juce::MathConstants<float>::halfPi);
            const float wetGain = std::sin (m * juce::MathConstants<float>::halfPi);
            left[i] = dryL * dryGain + wetL * wetGain;
            right[i] = dryR * dryGain + wetR * wetGain;
            peak = std::max (peak, std::max (std::abs (wetL), std::abs (wetR)));
        }
    }

    float prev = wetPeak.load();
    while (peak > prev && ! wetPeak.compare_exchange_weak (prev, peak))
    {
    }
}

void SoraReverbProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // JUCE の既定は、入力の数より後ろの出力チャンネルを消すので、モノ → ステレオで右が無音になる。
    // バイパスのあいだはドライをそのまま出し、モノ入力は左右に写す
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
}

juce::AudioProcessorEditor* SoraReverbProcessor::createEditor()
{
    return new SoraReverbEditor (*this);
}

// ---- 状態 ----

void SoraReverbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = parameters.copyState().createXml())
    {
        xml->setAttribute (editorWidthAttr, editorWidth.load());
        xml->setAttribute (editorHeightAttr, editorHeight.load());
        const int w = weather.load();
        xml->setAttribute (weatherAttr, w >= 0 ? juce::String (weathers[static_cast<size_t> (w)].name) : juce::String());
        xml->setAttribute (weatherModifiedAttr, weatherModified.load());
        copyXmlToBinary (*xml, destData);
    }
}

void SoraReverbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    const int width = clampEditorWidth (xml->getIntAttribute (editorWidthAttr, defaultEditorWidth));
    editorWidth = width;
    editorHeight = juce::roundToInt (width / editorAspect);
    const int savedWeather = findWeather (xml->getStringAttribute (weatherAttr).toStdString());
    const bool savedModified = xml->getBoolAttribute (weatherModifiedAttr, false);
    for (auto* attr : {editorWidthAttr, editorHeightAttr, weatherAttr, weatherModifiedAttr})
        xml->removeAttribute (attr);

    ++applyingWeather;
    parameters.replaceState (juce::ValueTree::fromXml (*xml));
    weather = savedWeather;
    weatherModified = savedModified;
    rememberWeatherValues();
    --applyingWeather;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SoraReverbProcessor();
}
