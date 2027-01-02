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

juce::AudioParameterFloatAttributes withText (std::function<juce::String (float)> toText, juce::String label)
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
        .withLabel (std::move (label));
}

juce::String dbText (float v) { return juce::String (v, 1) + " dB"; }
juce::String signedDbText (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }

/** パラメータを変えたときに、新しい値へなめらかに移る時間 (秒) */
constexpr double smoothingSeconds = 0.02;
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
                                                       param::driveDefaultDb, withText (dbText, "dB")));
    // 0 = Analog、100 = Tube。DAW には Tube の割合を出す
    layout.add (std::make_unique<AudioParameterFloat> (
        pid (param::character), "Character", NormalisableRange<float> (0.0f, 100.0f, 1.0f), param::characterDefault,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " % Tube"; }, "%")));
    layout.add (std::make_unique<AudioParameterFloat> (
        pid (param::outputGain), "Output", NormalisableRange<float> (param::outputMinDb, param::outputMaxDb, 0.1f),
        param::outputDefaultDb, withText (signedDbText, "dB")));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::link), "Link", param::linkDefault));
    return layout;
}

void HomuraSaturatorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    maxChunk = juce::jmax (1, samplesPerBlock);
    const auto numChannels = static_cast<size_t> (juce::jmax (1, getTotalNumOutputChannels()));

    // FIR (位相がずれない) で、遅延を整数にする
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        numChannels, static_cast<size_t> (oversamplingFactorLog2),
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampling->initProcessing (static_cast<size_t> (maxChunk));
    oversampling->reset();
    latency = juce::roundToInt (oversampling->getLatencyInSamples());
    referenceOversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        1, static_cast<size_t> (oversamplingFactorLog2), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true,
        true);
    referenceOversampling->initProcessing (static_cast<size_t> (maxChunk));
    referenceOversampling->reset();
    setLatencySamples (latency);

    const double osRate = sampleRate * oversamplingFactor;
    driveGain.reset (osRate, smoothingSeconds);
    characterMix.reset (osRate, smoothingSeconds);
    postGain.reset (osRate, smoothingSeconds);
    lastDriveDb = lastCharacter = -1.0f;
    const float d = driveDb->load(), c = character->load() * 0.01f;
    linkGainValue = sat::linkGain (skp::dsp::dbToGain (d), c);
    lastDriveDb = d;
    lastCharacter = c;
    driveGain.setCurrentAndTargetValue (skp::dsp::dbToGain (d));
    characterMix.setCurrentAndTargetValue (c);
    postGain.setCurrentAndTargetValue (static_cast<float> ((link->load() > 0.5f ? linkGainValue : 1.0))
                                       * skp::dsp::dbToGain (outputDb->load()));

    const auto osChunk = static_cast<size_t> (maxChunk * oversamplingFactor);
    driveBuf.assign (osChunk, 1.0f);
    mixBuf.assign (osChunk, 0.5f);
    gainBuf.assign (osChunk, 1.0f);

    for (auto& dc : dcBlockers)
        dc.prepare (sampleRate);

    monoInput.assign (static_cast<size_t> (maxChunk), 0.0f);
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
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    if (numSamples == 0 || numChannels == 0 || oversampling == nullptr || referenceOversampling == nullptr)
        return;

    // LINK の補正量は、Drive と Character が変わったときだけ計算し直す (音に応じて動かさない固定の補正)
    const float d = driveDb->load(), c = character->load() * 0.01f;
    if (! juce::exactlyEqual (d, lastDriveDb) || ! juce::exactlyEqual (c, lastCharacter))
    {
        linkGainValue = sat::linkGain (skp::dsp::dbToGain (d), c);
        lastDriveDb = d;
        lastCharacter = c;
    }
    driveGain.setTargetValue (skp::dsp::dbToGain (d));
    characterMix.setTargetValue (c);
    postGain.setTargetValue (static_cast<float> ((link->load() > 0.5f ? linkGainValue : 1.0))
                             * skp::dsp::dbToGain (outputDb->load()));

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

    // 入力のピークと、表示用の入力 (左右の平均)
    float peak = 0.0f;
    for (int i = 0; i < len; ++i)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = block.getSample (ch, i);
            sum += x;
            peak = juce::jmax (peak, std::abs (x));
        }
        monoInput[static_cast<size_t> (i)] = sum * channelScale;
    }
    if (peak > inputPeak.load (std::memory_order_relaxed))
        inputPeak.store (peak, std::memory_order_relaxed);

    // 4 倍のレートで歪ませる。左右で同じパラメータを使うよう、サンプルごとの値を先に並べる
    auto up = oversampling->processSamplesUp (block);
    const int osLen = static_cast<int> (up.getNumSamples());
    for (int j = 0; j < osLen; ++j)
    {
        driveBuf[static_cast<size_t> (j)] = driveGain.getNextValue();
        mixBuf[static_cast<size_t> (j)] = characterMix.getNextValue();
        gainBuf[static_cast<size_t> (j)] = postGain.getNextValue();
    }
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* x = up.getChannelPointer (static_cast<size_t> (ch));
        for (int j = 0; j < osLen; ++j)
        {
            const auto k = static_cast<size_t> (j);
            x[j] = static_cast<float> (sat::shape (driveBuf[k] * x[j], mixBuf[k])) * gainBuf[k];
        }
    }
    oversampling->processSamplesDown (block);

    // 表示用の入力を、歪ませずに同じオーバーサンプリングに通す (上げて下げるだけ)
    {
        float* mono = monoInput.data();
        juce::dsp::AudioBlock<float> monoBlock (&mono, 1, static_cast<size_t> (len));
        referenceOversampling->processSamplesUp (monoBlock);
        referenceOversampling->processSamplesDown (monoBlock);
    }

    for (int i = 0; i < len; ++i)
    {
        float sum = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            sum += block.getSample (ch, i);
        tap.pushSample ({monoInput[static_cast<size_t> (i)], sum * channelScale});

        // Tube の曲線は非対称なので直流が出る。表示用に渡したあとで取り除く
        // (取り除くフィルターは低域の位相を少し動かすので、入力との比べ方がずれないよう、渡すのは前の信号)
        for (int ch = 0; ch < numChannels; ++ch)
            block.setSample (ch, i, dcBlockers[static_cast<size_t> (ch)].process (block.getSample (ch, i)));
    }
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
