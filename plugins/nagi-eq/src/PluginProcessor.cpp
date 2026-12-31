#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <skp/dsp/decibels.h>

namespace
{
/** バンドの値を追従させる単位 (サンプル)。この長さごとに係数を作り直す */
constexpr int subBlock = 32;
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
    const auto approach = [k] (double& v, double t, bool logScale)
    {
        if (logScale)
            v = std::exp (std::log (v) + (std::log (t) - std::log (v)) * k);
        else
            v += (t - v) * k;
    };

    const double oldFreq = st.freq, oldGain = st.gainDb, oldQ = st.q;
    approach (st.freq, target.freq, true);
    approach (st.gainDb, target.gainDb, false);
    approach (st.q, target.q, true);

    if (std::abs (st.freq - oldFreq) > 1.0e-6 * st.freq || std::abs (st.gainDb - oldGain) > 1.0e-6 ||
        std::abs (st.q - oldQ) > 1.0e-6 * st.q)
        st.design = skp::dsp::designBand ({st.type, st.freq, st.gainDb, st.q, st.sections}, currentSampleRate);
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
