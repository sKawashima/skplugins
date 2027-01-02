#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

#include <skp/dsp/decibels.h>
#include <skp/dsp/saturation.h>

namespace
{
using namespace homura;
namespace sat = skp::dsp::saturation;

const char* const editorWidthAttr = "editorWidth";
const char* const editorHeightAttr = "editorHeight";

int clampEditorWidth (int w)
{
    return juce::jlimit (HomuraSaturatorProcessor::minEditorWidth, HomuraSaturatorProcessor::maxEditorWidth, w);
}

juce::ParameterID pid (const char* id) { return {id, param::version}; }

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

/** パラメータの値が有限でなければ (保存された状態などから入りうる) fallback にする。NaN が音の処理の状態に残るのを防ぐ */
float finiteOr (float v, float fallback) { return std::isfinite (v) ? v : fallback; }

juce::String dbText (float v) { return juce::String (v, 1) + " dB"; }
juce::String signedDbText (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }

/** パラメータを変えたときに、新しい値へなめらかに移る時間 (秒) */
constexpr double smoothingSeconds = 0.02;
/** LINK が音量を追う時定数。短いと音の強弱で倍率が動き (0.3 秒で最大 3 dB)、長いと素材が変わったときの追従が遅れる (PR #37 の評価) */
constexpr double linkTimeConstantSeconds = 1.0;
} // namespace

HomuraSaturatorProcessor::HomuraSaturatorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    driveDb = parameters.getRawParameterValue (param::drive);
    character = parameters.getRawParameterValue (param::character);
    outputDb = parameters.getRawParameterValue (param::outputGain);
    link = parameters.getRawParameterValue (param::link);
}

juce::AudioProcessorValueTreeState::ParameterLayout HomuraSaturatorProcessor::createParameterLayout()
{
    using juce::AudioParameterFloat;
    using juce::NormalisableRange;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterFloat> (pid (param::drive), "Drive",
                                                       NormalisableRange<float> (param::driveMinDb, param::driveMaxDb, 0.1f),
                                                       param::driveDefaultDb, withText (dbText, "dB", param::driveDefaultDb)));
    // 0 = Analog、100 = Tube。DAW には Tube の割合を出す
    layout.add (std::make_unique<AudioParameterFloat> (
        pid (param::character), "Character", NormalisableRange<float> (0.0f, 100.0f, 1.0f), param::characterDefault,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " % Tube"; }, "%", param::characterDefault)));
    layout.add (std::make_unique<AudioParameterFloat> (
        pid (param::outputGain), "Output", NormalisableRange<float> (param::outputMinDb, param::outputMaxDb, 0.1f),
        param::outputDefaultDb, withText (signedDbText, "dB", param::outputDefaultDb)));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::link), "Link", param::linkDefault));
    return layout;
}

void HomuraSaturatorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maxChunk = juce::jmax (1, samplesPerBlock);
    const auto numChannels = static_cast<size_t> (juce::jmax (1, getTotalNumOutputChannels()));

    // FIR (位相がずれない) の標準品質。遅延がもとから整数なので、JUCE は遅延を整数にするフィルターを足さない
    constexpr bool maxQuality = false;
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, static_cast<size_t> (oversamplingFactorLog2),
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, maxQuality, true);
    oversampling->initProcessing (static_cast<size_t> (maxChunk));
    oversampling->reset();
    latency = juce::roundToInt (oversampling->getLatencyInSamples());
    referenceOversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, static_cast<size_t> (oversamplingFactorLog2), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
        maxQuality, true);
    referenceOversampling->initProcessing (static_cast<size_t> (maxChunk));
    referenceOversampling->reset();
    setLatencySamples (latency);

    const double osRate = sampleRate * oversamplingFactor;
    driveGain.reset (osRate, smoothingSeconds);
    characterMix.reset (osRate, smoothingSeconds);
    linkAmount.reset (sampleRate, smoothingSeconds);
    outputGain.reset (sampleRate, smoothingSeconds);
    driveGain.setCurrentAndTargetValue (skp::dsp::dbToGain (finiteOr (driveDb->load(), param::driveDefaultDb)));
    characterMix.setCurrentAndTargetValue (finiteOr (character->load(), param::characterDefault) * 0.01f);
    linkAmount.setCurrentAndTargetValue (link->load() > 0.5f ? 1.0f : 0.0f);
    outputGain.setCurrentAndTargetValue (skp::dsp::dbToGain (finiteOr (outputDb->load(), param::outputDefaultDb)));
    loudnessMatch.prepare (sampleRate, linkTimeConstantSeconds);
    linkGain.store (1.0f, std::memory_order_relaxed);

    const auto osChunk = static_cast<size_t> (maxChunk * oversamplingFactor);
    driveBuf.assign (osChunk, 1.0f);
    mixBuf.assign (osChunk, 0.5f);

    for (auto& dc : dcBlockers)
        dc.prepare (sampleRate, dcCutoffHz);

    referenceInput.setSize (static_cast<int> (numChannels), maxChunk);
    referenceInput.clear();

    // バイパス中も同じだけ遅らせる (DAW は報告した遅延を補正し続けるので、そのまま通すと前にずれる)
    for (auto& d : bypassDelay)
        d.assign (static_cast<size_t> (juce::jmax (1, latency)), 0.0f);
    bypassPosition = 0;
    bypassScratch.setSize (static_cast<int> (numChannels), maxChunk);
}

void HomuraSaturatorProcessor::reset()
{
    // ホストが再生を止めたときなど。係数は残し、フィルターの履歴だけを消す (前の音が次の再生の頭に残らないように)
    if (oversampling != nullptr)
        oversampling->reset();
    if (referenceOversampling != nullptr)
        referenceOversampling->reset();
    for (auto& dc : dcBlockers)
        dc.reset();
    loudnessMatch.reset();
    linkGain.store (1.0f, std::memory_order_relaxed);
    for (auto& d : bypassDelay)
        std::fill (d.begin(), d.end(), 0.0f);
    bypassPosition = 0;
}

void HomuraSaturatorProcessor::runBypassDelay (juce::AudioBuffer<float>& buffer, bool replace) noexcept
{
    const int numChannels = juce::jmin (buffer.getNumChannels(), static_cast<int> (bypassDelay.size()));
    if (latency <= 0 || bypassDelay[0].size() != static_cast<size_t> (latency))
        return;
    int position = bypassPosition;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& line = bypassDelay[static_cast<size_t> (ch)];
        auto* x = buffer.getWritePointer (ch);
        position = bypassPosition;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float delayed = line[static_cast<size_t> (position)];
            line[static_cast<size_t> (position)] = x[i];
            if (replace)
                x[i] = delayed;
            if (++position == latency)
                position = 0;
        }
    }
    bypassPosition = position;
}

void HomuraSaturatorProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    // バイパス中も、裏で同じ処理を回し続ける (結果は捨てる)。フィルターの履歴が今の音のまま保たれるので、
    // バイパスを外したときに古い音や、履歴を消したぶんの無音 (クリック) が出ない
    const int numChannels = juce::jmin (buffer.getNumChannels(), bypassScratch.getNumChannels());
    for (int start = 0; start < buffer.getNumSamples(); start += bypassScratch.getNumSamples())
    {
        const int n = juce::jmin (bypassScratch.getNumSamples(), buffer.getNumSamples() - start);
        for (int ch = 0; ch < numChannels; ++ch)
            bypassScratch.copyFrom (ch, 0, buffer, ch, start, n);
        juce::AudioBuffer<float> view (bypassScratch.getArrayOfWritePointers(), numChannels, n);
        processActive (view);
    }
    // 音は、報告した遅延と同じだけ遅らせた入力にする。遅延には処理中も入力を入れ続けているので、入った瞬間から続いている
    runBypassDelay (buffer, true);
}
bool HomuraSaturatorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void HomuraSaturatorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    // バイパスに入った瞬間から遅らせた入力を出せるよう、処理中も遅延に入力を入れておく
    runBypassDelay (buffer, false);
    processActive (buffer);
}

void HomuraSaturatorProcessor::processActive (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    if (numSamples == 0 || numChannels == 0 || oversampling == nullptr || referenceOversampling == nullptr)
        return;

    driveGain.setTargetValue (skp::dsp::dbToGain (finiteOr (driveDb->load(), param::driveDefaultDb)));
    characterMix.setTargetValue (finiteOr (character->load(), param::characterDefault) * 0.01f);
    linkAmount.setTargetValue (link->load() > 0.5f ? 1.0f : 0.0f);
    outputGain.setTargetValue (skp::dsp::dbToGain (finiteOr (outputDb->load(), param::outputDefaultDb)));

    // オーバーサンプリングは prepareToPlay で決めた長さまでしか扱えないので、それより長いブロックは分けて処理する
    juce::dsp::AudioBlock<float> whole (buffer.getArrayOfWritePointers(), static_cast<size_t> (numChannels),
                                        static_cast<size_t> (numSamples));
    for (int start = 0; start < numSamples; start += maxChunk)
    {
        const int len = juce::jmin (maxChunk, numSamples - start);
        processChunk (whole.getSubBlock (static_cast<size_t> (start), static_cast<size_t> (len)));
    }
    tap.publish();
}

void HomuraSaturatorProcessor::processChunk (juce::dsp::AudioBlock<float> block)
{
    const int len = static_cast<int> (block.getNumSamples());
    const int numChannels = static_cast<int> (block.getNumChannels());
    const float channelScale = 1.0f / static_cast<float> (numChannels);

    // 入力のピークと、歪ませない入力の写し (LINK と表示で、出力と比べる)
    float peak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* ref = referenceInput.getWritePointer (ch);
        for (int i = 0; i < len; ++i)
        {
            // 前段から NaN や無限大が来ても、フィルターの状態に残って出力がずっと NaN にならないよう 0 にする
            float x = block.getSample (ch, i);
            if (! std::isfinite (x))
            {
                x = 0.0f;
                block.setSample (ch, i, x);
            }
            ref[i] = x;
            peak = juce::jmax (peak, std::abs (x));
        }
    }
    if (peak > inputPeak.load (std::memory_order_relaxed))
        inputPeak.store (peak, std::memory_order_relaxed);

    // 8 倍のレートで歪ませる。左右で同じパラメータを使うよう、サンプルごとの値を先に並べる
    auto up = oversampling->processSamplesUp (block);
    const int osLen = static_cast<int> (up.getNumSamples());
    for (int j = 0; j < osLen; ++j)
    {
        driveBuf[static_cast<size_t> (j)] = driveGain.getNextValue();
        mixBuf[static_cast<size_t> (j)] = characterMix.getNextValue();
    }
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* x = up.getChannelPointer (static_cast<size_t> (ch));
        for (int j = 0; j < osLen; ++j)
        {
            const auto k = static_cast<size_t> (j);
            x[j] = static_cast<float> (sat::shape (driveBuf[k] * x[j], mixBuf[k]));
        }
    }
    oversampling->processSamplesDown (block);

    // 入力の写しを、歪ませずに同じオーバーサンプリングに通す (上げて下げるだけ)。時刻と帯域が出力とそろう
    {
        juce::dsp::AudioBlock<float> refBlock (referenceInput.getArrayOfWritePointers(),
                                               static_cast<size_t> (numChannels), static_cast<size_t> (len));
        referenceOversampling->processSamplesUp (refBlock);
        referenceOversampling->processSamplesDown (refBlock);
    }

    float lastLinkGain = 1.0f;
    for (int i = 0; i < len; ++i)
    {
        std::array<float, 2> inCh{}, outCh{};
        float inSum = 0.0f, outSum = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            inCh[static_cast<size_t> (ch)] = referenceInput.getSample (ch, i);
            outCh[static_cast<size_t> (ch)] = block.getSample (ch, i);
            inSum += inCh[static_cast<size_t> (ch)];
            outSum += outCh[static_cast<size_t> (ch)];
        }
        const float in = inSum * channelScale, out = outSum * channelScale; // 表示用は左右の平均

        // LINK: 歪ませる前 (時刻をそろえた入力) と後の音量をチャンネルごとに追い続け、ON のぶんだけ倍率を掛ける
        lastLinkGain = loudnessMatch.process (inCh.data(), outCh.data(), numChannels);
        const float amount = linkAmount.getNextValue();
        const float gain = (1.0f + amount * (lastLinkGain - 1.0f)) * outputGain.getNextValue();

        tap.pushSample ({in, out * gain});

        // Tube の曲線は非対称なので直流が出る。表示用に渡したあとで取り除く
        // (取り除くフィルターは低域の位相を少し動かすので、入力との比べ方がずれないよう、渡すのは前の信号)
        for (int ch = 0; ch < numChannels; ++ch)
            block.setSample (ch, i, dcBlockers[static_cast<size_t> (ch)].process (block.getSample (ch, i) * gain));
    }
    linkGain.store (lastLinkGain, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* HomuraSaturatorProcessor::createEditor()
{
    return new HomuraSaturatorEditor (*this);
}

juce::Point<int> HomuraSaturatorProcessor::getEditorSize() const
{
    const juce::ScopedLock lock (editorSizeLock);
    return {editorWidth, editorHeight};
}

void HomuraSaturatorProcessor::setEditorSize (int width, int height)
{
    const juce::ScopedLock lock (editorSizeLock);
    editorWidth = width;
    editorHeight = height;
}

void HomuraSaturatorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // copyState は APVTS が自分でロックを取る
    if (const auto xml = parameters.copyState().createXml())
    {
        {
            const juce::ScopedLock lock (editorSizeLock);
            xml->setAttribute (editorWidthAttr, editorWidth);
            xml->setAttribute (editorHeightAttr, editorHeight);
        }
        copyXmlToBinary (*xml, destData);
    }
}

void HomuraSaturatorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    {
        const juce::ScopedLock lock (editorSizeLock);
        editorWidth = clampEditorWidth (xml->getIntAttribute (editorWidthAttr, defaultEditorWidth));
        editorHeight = juce::roundToInt (editorWidth * static_cast<double> (defaultEditorHeight) / defaultEditorWidth);
    }
    xml->removeAttribute (editorWidthAttr);
    xml->removeAttribute (editorHeightAttr);
    parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HomuraSaturatorProcessor();
}
