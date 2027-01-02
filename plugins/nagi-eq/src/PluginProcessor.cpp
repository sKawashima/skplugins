#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <skp/dsp/decibels.h>

namespace
{
/** 値の追従の時定数 (秒) */
constexpr double smoothingSeconds = 0.02;
/** オン/オフ・追加・削除・種類の切り替えのクロスフェードの長さ (秒) */
constexpr double fadeSeconds = 0.02;

/** 段の組み方が変わる (クロスフェードで切り替える要る) か。スロープ (段の数) が効くのは HP / LP だけ */
bool structureDiffers (const skp::dsp::BandSettings& target, skp::dsp::BandType type, int sections)
{
    using skp::dsp::BandType;
    const bool pass = target.type == BandType::highPass || target.type == BandType::lowPass;
    return target.type != type || (pass && target.sections != sections);
}

/** 値を目標に近づける。k は 1 回で縮める割合。周波数と Q は対数の目盛りで近づける */
void approach (double& v, double target, double k, bool logScale) noexcept
{
    if (logScale)
        v = std::exp (std::log (v) + (std::log (target) - std::log (v)) * k);
    else
        v += (target - v) * k;
}

/** 有限でない値・0 以下の周波数と Q は使わず、fallback の値のまま保つ */
skp::dsp::BandSettings sanitise (skp::dsp::BandSettings s, const skp::dsp::BandSettings& fallback) noexcept
{
    if (!std::isfinite (s.freq) || s.freq <= 0.0)
        s.freq = fallback.freq;
    if (!std::isfinite (s.gainDb))
        s.gainDb = fallback.gainDb;
    if (!std::isfinite (s.q) || s.q <= 0.0)
        s.q = fallback.q;
    return s;
}
} // namespace

NagiEqProcessor::NagiEqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", nagi::createParameterLayout())
{
    bandParams = nagi::getBandPointers (parameters);
    outputGainDb = parameters.getRawParameterValue (nagi::outputGainId);
}

double NagiEqProcessor::getDisplaySampleRate() const noexcept
{
    const auto sr = getSampleRate();
    return sr > 0.0 ? sr : 48000.0;
}

void NagiEqProcessor::resetBand (BandState& st, const nagi::BandParamPointers& p)
{
    const auto s = p.settings();
    st.type = s.type;
    st.sections = s.sections;
    // 有限でない値は使わず、今の値のまま保つ (updateBand と同じ)
    if (std::isfinite (s.freq) && s.freq > 0.0)
        st.freq = s.freq;
    if (std::isfinite (s.gainDb))
        st.gainDb = s.gainDb;
    if (std::isfinite (s.q) && s.q > 0.0)
        st.q = s.q;
    st.design = skp::dsp::designBand ({st.type, st.freq, st.gainDb, st.q, st.sections}, currentSampleRate);
    for (auto& ch : st.filters)
        for (auto& f : ch)
            f.reset();
}

void NagiEqProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    for (int b = 0; b < nagi::maxBands; ++b)
    {
        auto& st = bands[static_cast<size_t> (b)];
        const auto& p = bandParams[static_cast<size_t> (b)];
        resetBand (st, p);
        st.active = p.isUsed() && p.isOn();
        st.mix = st.active ? 1.0f : 0.0f;
    }
    solo = {};
    outputGain.reset (sampleRate, 0.02);
    const float outDb = outputGainDb->load();
    outputGain.setCurrentAndTargetValue (skp::dsp::dbToGain (std::isfinite (outDb) ? outDb : 0.0f));
}

bool NagiEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void NagiEqProcessor::updateBand (BandState& st, const nagi::BandParamPointers& p, int numSamples)
{
    auto target = p.settings();
    // 文字入力などで有限でない値が来ても、フィルターの状態を壊さないよう、今の値のまま保つ
    if (!std::isfinite (target.freq) || target.freq <= 0.0)
        target.freq = st.freq;
    if (!std::isfinite (target.gainDb))
        target.gainDb = st.gainDb;
    if (!std::isfinite (target.q) || target.q <= 0.0)
        target.q = st.q;
    const bool wantActive = p.isUsed() && p.isOn();
    const bool structureChanged = structureDiffers (target, st.type, st.sections);

    if (st.mix <= 0.0f)
    {
        // 音に出ていない間に、種類・段の数を切り替え、値も目標にそろえる
        if (wantActive && (structureChanged || !st.active))
            resetBand (st, p);
        st.active = wantActive;
    }

    const double k = 1.0 - std::exp (-numSamples / (smoothingSeconds * currentSampleRate));
    const double oldFreq = st.freq, oldGain = st.gainDb, oldQ = st.q;
    approach (st.freq, target.freq, k, true);
    approach (st.gainDb, target.gainDb, k, false);
    approach (st.q, target.q, k, true);

    if (std::abs (st.freq - oldFreq) > 1.0e-6 * st.freq || std::abs (st.gainDb - oldGain) > 1.0e-6 ||
        std::abs (st.q - oldQ) > 1.0e-6 * st.q)
        st.design = skp::dsp::designBand ({st.type, st.freq, st.gainDb, st.q, st.sections}, currentSampleRate);
}

skp::dsp::BandSettings NagiEqProcessor::soloTarget (int band, const skp::dsp::BandSettings& fallback) const noexcept
{
    return sanitise (bandParams[static_cast<size_t> (band)].settings(), fallback);
}

void NagiEqProcessor::startVoice (SoloVoice& v, int band, float level)
{
    // 鳴らし始めは目標の値にそろえる (クロスフェードで入るので、値の追従は要らない)
    v.band = band;
    v.settings = soloTarget (band, v.settings);
    v.design = nagi::core::designSolo (v.settings, currentSampleRate);
    v.designed = v.settings;
    v.level = level;
    for (auto& ch : v.filters)
        for (auto& f : ch)
            f.reset();
}

void NagiEqProcessor::updateVoice (SoloVoice& v, int numSamples)
{
    const auto target = soloTarget (v.band, v.settings);
    const double k = 1.0 - std::exp (-numSamples / (smoothingSeconds * currentSampleRate));
    auto& s = v.settings;
    approach (s.freq, target.freq, k, true);
    approach (s.gainDb, target.gainDb, k, false);
    approach (s.q, target.q, k, true);
    const auto& d = v.designed;
    if (std::abs (s.freq - d.freq) > 1.0e-6 * s.freq || std::abs (s.gainDb - d.gainDb) > 1.0e-6 ||
        std::abs (s.q - d.q) > 1.0e-6 * s.q)
    {
        v.design = nagi::core::designSolo (s, currentSampleRate);
        v.designed = s;
    }
}

void NagiEqProcessor::processSolo (juce::AudioBuffer<float>& buffer, const DryBlock& dry, int start, int n,
                                   int numChannels, float fadeStep)
{
    int requested = soloBand.load();
    if (requested < 0 || requested >= nagi::maxBands || !bandParams[static_cast<size_t> (requested)].isUsed())
        requested = -1;

    auto* cur = &solo.voices[static_cast<size_t> (solo.current)];
    if (requested >= 0)
    {
        if (solo.mix <= 0.0f)
        {
            // ソロの音が出ていないところから入る: 1 系統だけで鳴らし始め、EQ の音からクロスフェードする
            solo.voices = {};
            solo.current = 0;
            cur = &solo.voices[0];
            startVoice (*cur, requested, 1.0f);
        }
        else if (cur->band != requested ||
                 nagi::core::soloStructureDiffers (soloTarget (requested, cur->settings), cur->settings))
        {
            // 聞くバンドが移った・段の組み方が変わった: もう一方の系統で鳴らし始め、直接クロスフェードする。
            // もう一方がまだ鳴り終わっていなければ、鳴り終わるまで今の系統のまま待つ (長くても 20 ms)
            auto& other = solo.voices[static_cast<size_t> (1 - solo.current)];
            if (other.level <= 0.0f)
            {
                startVoice (other, requested, 0.0f);
                solo.current = 1 - solo.current;
                cur = &other;
            }
        }
    }

    const float targetMix = requested >= 0 ? 1.0f : 0.0f;
    if (solo.mix <= 0.0f && targetMix <= 0.0f)
        return;

    for (auto& v : solo.voices)
        if (v.band >= 0 && (v.level > 0.0f || &v == cur))
            updateVoice (v, n);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = buffer.getWritePointer (ch, start);
        const auto& in = dry[static_cast<size_t> (ch)];
        float mix = solo.mix;
        std::array<float, 2> levels{solo.voices[0].level, solo.voices[1].level};
        for (int i = 0; i < n; ++i)
        {
            const float x = in[static_cast<size_t> (i)];
            float soloOut = 0.0f;
            for (size_t vi = 0; vi < 2; ++vi)
            {
                auto& v = solo.voices[vi];
                const float target = static_cast<int> (vi) == solo.current ? 1.0f : 0.0f;
                auto& level = levels[vi];
                if (v.band < 0 || (level <= 0.0f && target <= 0.0f))
                    continue;
                auto& filters = v.filters[static_cast<size_t> (ch)];
                float y = x;
                for (int s = 0; s < v.design.filter.count; ++s)
                    y = filters[static_cast<size_t> (s)].process (v.design.filter.sections[static_cast<size_t> (s)], y);
                level = target > level ? juce::jmin (target, level + fadeStep) : juce::jmax (target, level - fadeStep);
                soloOut += level * static_cast<float> (v.design.gain) * y;
            }

            mix = targetMix > mix ? juce::jmin (targetMix, mix + fadeStep) : juce::jmax (targetMix, mix - fadeStep);
            data[i] += mix * (soloOut - data[i]);
        }
        if (ch == numChannels - 1)
        {
            solo.mix = mix;
            solo.voices[0].level = levels[0];
            solo.voices[1].level = levels[1];
        }
    }
}

void NagiEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || currentSampleRate <= 0.0)
        return;

    preTap.push (buffer.getReadPointer (0), numChannels > 1 ? buffer.getReadPointer (1) : nullptr, numSamples);

    const auto fadeStep = static_cast<float> (1.0 / (fadeSeconds * currentSampleRate));

    for (int start = 0; start < numSamples; start += subBlock)
    {
        const int n = juce::jmin (subBlock, numSamples - start);

        // ソロは EQ に入ってきた音から抜くので、バンドを掛ける前の音を取っておく
        DryBlock dry;
        for (int ch = 0; ch < numChannels; ++ch)
            std::copy_n (buffer.getReadPointer (ch, start), n, dry[static_cast<size_t> (ch)].begin());

        for (int b = 0; b < nagi::maxBands; ++b)
        {
            auto& st = bands[static_cast<size_t> (b)];
            const auto& p = bandParams[static_cast<size_t> (b)];
            updateBand (st, p, n);

            const auto t = p.settings();
            const bool structureChanged = structureDiffers (t, st.type, st.sections);
            const float targetMix = st.active && p.isUsed() && p.isOn() && !structureChanged ? 1.0f : 0.0f;
            if (st.mix <= 0.0f && targetMix <= 0.0f)
                continue;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer (ch, start);
                auto& filters = st.filters[static_cast<size_t> (ch)];
                float mix = st.mix;
                for (int i = 0; i < n; ++i)
                {
                    float y = data[i];
                    for (int s = 0; s < st.design.count; ++s)
                        y = filters[static_cast<size_t> (s)].process (st.design.sections[static_cast<size_t> (s)], y);

                    mix = targetMix > mix ? juce::jmin (targetMix, mix + fadeStep)
                                          : juce::jmax (targetMix, mix - fadeStep);
                    data[i] += mix * (y - data[i]);
                }
                if (ch == numChannels - 1)
                    st.mix = mix;
            }
        }

        processSolo (buffer, dry, start, n, numChannels, fadeStep);
    }

    // 有限でない値 (文字入力の "nan" など) では、0 dB にする
    const float outDb = outputGainDb->load();
    outputGain.setTargetValue (skp::dsp::dbToGain (std::isfinite (outDb) ? outDb : 0.0f));
    outputGain.applyGain (buffer, numSamples);

    postTap.push (buffer.getReadPointer (0), numChannels > 1 ? buffer.getReadPointer (1) : nullptr, numSamples);
}

juce::AudioProcessorEditor* NagiEqProcessor::createEditor()
{
    return new NagiEqEditor (*this);
}

void NagiEqProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    uiSettings.writeTo (state);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void NagiEqProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            uiSettings.readFrom (tree);
            parameters.replaceState (tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NagiEqProcessor();
}
