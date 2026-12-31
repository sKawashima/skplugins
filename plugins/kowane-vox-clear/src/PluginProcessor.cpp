#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

#include <skp/dsp/decibels.h>

namespace
{
using namespace kowane;

const char* const editorWidthAttr = "editorWidth";
const char* const editorHeightAttr = "editorHeight";

int clampEditorWidth (int w)
{
    return juce::jlimit (KowaneVoxClearProcessor::minEditorWidth, KowaneVoxClearProcessor::maxEditorWidth, w);
}

enum Module
{
    hpModule,
    gateModule,
    deessModule,
    compModule
};

juce::ParameterID pid (const char* id) { return {id, param::version}; }

juce::AudioParameterFloatAttributes withText (std::function<juce::String (float)> toText, juce::String label)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (std::move (label))
        .withStringFromValueFunction ([f = std::move (toText)] (float v, int) { return f (v); });
}
} // namespace

KowaneVoxClearProcessor::KowaneVoxClearProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    hpOn = parameters.getRawParameterValue (param::hpOn);
    hpFreq = parameters.getRawParameterValue (param::hpFreq);
    gateOn = parameters.getRawParameterValue (param::gateOn);
    gateThreshold = parameters.getRawParameterValue (param::gateThreshold);
    deessOn = parameters.getRawParameterValue (param::deessOn);
    deessAmount = parameters.getRawParameterValue (param::deessAmount);
    compOn = parameters.getRawParameterValue (param::compOn);
    compPeakReduction = parameters.getRawParameterValue (param::compPeakReduction);
    compAutoGain = parameters.getRawParameterValue (param::compAutoGain);
    outputGainDb = parameters.getRawParameterValue (param::outputGain);
}

juce::AudioProcessorValueTreeState::ParameterLayout KowaneVoxClearProcessor::createParameterLayout()
{
    // 範囲と初期値は Issue #20 で決めたもの
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::hpOn), "High Pass", true));
    juce::NormalisableRange<float> hpRange (20.0f, 400.0f, 0.1f);
    hpRange.setSkewForCentre (89.4f); // 20–400 Hz の幾何平均を真ん中に
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::hpFreq), "High Pass Freq", hpRange, 80.0f,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; }, "Hz")));

    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::gateOn), "Gate", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::gateThreshold), "Gate Threshold", juce::NormalisableRange<float> (-80.0f, -20.0f, 0.1f), -55.0f,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " dB"; }, "dB")));

    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::deessOn), "De-Ess", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::deessAmount), "De-Ess Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }, "%")));

    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::compOn), "Opto Comp", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::compPeakReduction), "Peak Reduction", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        dsp::OptoComp::defaultPeakReduction,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)); }, {})));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::compAutoGain), "Auto Gain", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::outputGain), "Output Gain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        withText ([] (float v) { return juce::String (v, 1) + " dB"; }, "dB")));

    return layout;
}

void KowaneVoxClearProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);

    for (auto& hp : highPass)
        hp.prepare (sampleRate);
    gate.prepare (sampleRate);
    deEsser.prepare (sampleRate);
    comp.prepare (sampleRate);
    waveTap.prepare (sampleRate);

    hpCutoff.reset (sampleRate, 0.05);
    hpCutoff.setCurrentAndTargetValue (hpFreq->load());
    for (auto& hp : highPass)
        hp.setCutoff (hpCutoff.getCurrentValue());

    deessAmountSmoothed.reset (sampleRate, 0.05);
    deessAmountSmoothed.setCurrentAndTargetValue (deessAmount->load() * 0.01f);

    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (skp::dsp::dbToGain (outputGainDb->load()));

    const std::array<std::atomic<float>*, 4> ons{hpOn, gateOn, deessOn, compOn};
    for (std::size_t i = 0; i < wet.size(); ++i)
    {
        wet[i].reset (sampleRate, 0.01);
        wet[i].setCurrentAndTargetValue (ons[i]->load() > 0.5f ? 1.0f : 0.0f);
    }
}

bool KowaneVoxClearProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // モノ / ステレオ (Issue #20)
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void KowaneVoxClearProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = numChannels; c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
    if (numChannels == 0)
        return;

    hpCutoff.setTargetValue (hpFreq->load());
    gate.setThresholdDb (gateThreshold->load());
    deessAmountSmoothed.setTargetValue (deessAmount->load() * 0.01f);
    comp.setPeakReduction (compPeakReduction->load());
    comp.setAutoGain (compAutoGain->load() > 0.5f);
    outputGain.setTargetValue (skp::dsp::dbToGain (outputGainDb->load()));
    wet[hpModule].setTargetValue (hpOn->load() > 0.5f ? 1.0f : 0.0f);
    wet[gateModule].setTargetValue (gateOn->load() > 0.5f ? 1.0f : 0.0f);
    wet[deessModule].setTargetValue (deessOn->load() > 0.5f ? 1.0f : 0.0f);
    wet[compModule].setTargetValue (compOn->load() > 0.5f ? 1.0f : 0.0f);

    std::array<float*, 2> ch{buffer.getWritePointer (0), numChannels > 1 ? buffer.getWritePointer (1) : nullptr};
    const float channelScale = 1.0f / static_cast<float> (numChannels);

    // 各段のあとの左右の平均 / 大きい方の絶対値を取るための小さな関数
    auto mean = [&] (const std::array<float, 2>& f) { return (numChannels > 1 ? f[0] + f[1] : f[0]) * channelScale; };
    auto peak = [&] (const std::array<float, 2>& f)
    { return numChannels > 1 ? juce::jmax (std::abs (f[0]), std::abs (f[1])) : std::abs (f[0]); };
    auto mix = [&] (std::array<float, 2>& dry, const std::array<float, 2>& processed, float w)
    {
        for (int c = 0; c < numChannels; ++c)
            dry[static_cast<std::size_t> (c)] += w * (processed[static_cast<std::size_t> (c)] - dry[static_cast<std::size_t> (c)]);
    };

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        std::array<float, 2> x{ch[0][i], numChannels > 1 ? ch[1][i] : 0.0f};
        inputMeter.push (peak (x));

        // ハイパス
        if (hpCutoff.isSmoothing())
        {
            const float hz = hpCutoff.getNextValue();
            for (auto& hp : highPass)
                hp.setCutoff (hz);
        }
        const float hpBefore = mean (x);
        std::array<float, 2> y = x;
        for (int c = 0; c < numChannels; ++c)
            y[static_cast<std::size_t> (c)] = highPass[static_cast<std::size_t> (c)].process (x[static_cast<std::size_t> (c)]);
        mix (x, y, wet[hpModule].getNextValue());
        const float hpAfter = mean (x);

        // ゲート (左右の大きい方で開き閉めする)
        const float gateBefore = peak (x);
        const float g = gate.process (gateBefore);
        for (int c = 0; c < numChannels; ++c)
            y[static_cast<std::size_t> (c)] = x[static_cast<std::size_t> (c)] * g;
        mix (x, y, wet[gateModule].getNextValue());
        const float gateAfter = peak (x);

        // De-esser
        const float deessBefore = mean (x);
        deEsser.setAmount (deessAmountSmoothed.getNextValue());
        y = x;
        deEsser.process (y.data(), numChannels);
        mix (x, y, wet[deessModule].getNextValue());
        const float deessAfter = mean (x);

        // 光学式コンプ (サイドチェーンは、持ち上げる前の出力の左右の大きい方)
        const float compBefore = peak (x);
        const float cg = comp.gain();
        for (int c = 0; c < numChannels; ++c)
            y[static_cast<std::size_t> (c)] = x[static_cast<std::size_t> (c)] * cg;
        comp.update (peak (y));
        const float compWet = wet[compModule].getNextValue();
        // 波形の AFTER は持ち上げる前 (Issue #20)
        const float compAfter = compBefore + compWet * (peak (y) - compBefore);
        const float makeup = comp.makeupGain();
        for (int c = 0; c < numChannels; ++c)
            y[static_cast<std::size_t> (c)] *= makeup;
        mix (x, y, compWet);

        const float out = outputGain.getNextValue();
        for (int c = 0; c < numChannels; ++c)
            ch[static_cast<std::size_t> (c)][i] = x[static_cast<std::size_t> (c)] * out;
        x[0] *= out;
        x[1] *= out;
        outputMeter.push (peak (x));

        spectrumTap.push (hpBefore, hpAfter, deessBefore, deessAfter);
        waveTap.push (gateBefore, gateAfter, compBefore, compAfter);
    }
    spectrumTap.publish();
}

juce::AudioProcessorEditor* KowaneVoxClearProcessor::createEditor()
{
    return new KowaneVoxClearEditor (*this);
}

juce::Point<int> KowaneVoxClearProcessor::getEditorSize() const
{
    const juce::ScopedLock lock (editorSizeLock);
    return {editorWidth, editorHeight};
}

void KowaneVoxClearProcessor::setEditorSize (int width, int height)
{
    const juce::ScopedLock lock (editorSizeLock);
    editorWidth = width;
    editorHeight = height;
}

void KowaneVoxClearProcessor::getStateInformation (juce::MemoryBlock& destData)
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

void KowaneVoxClearProcessor::setStateInformation (const void* data, int sizeInBytes)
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
    return new KowaneVoxClearProcessor();
}
