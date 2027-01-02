#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"

namespace
{
using namespace shime;

const char* const editorWidthAttr = "editorWidth";
const char* const editorHeightAttr = "editorHeight";
// Link の持ち上げ量 (LinkGain::State)。パラメータではないので、状態の XML の属性に残す
const char* const linkValueAttr = "linkGainDb";
const char* const linkOnAttr = "linkGainOn";

juce::ParameterID pid (const char* id) { return {id, param::version}; }

int clampEditorWidth (int w)
{
    return juce::jlimit (ShimeCompProcessor::minEditorWidth, ShimeCompProcessor::maxEditorWidth, w);
}
} // namespace

ShimeCompProcessor::ShimeCompProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    mode = parameters.getRawParameterValue (param::mode);
    reduction = parameters.getRawParameterValue (param::reduction);
    output = parameters.getRawParameterValue (param::output);
    link = parameters.getRawParameterValue (param::link);
    parameters.addParameterListener (param::link, this);
    transformer = parameters.getRawParameterValue (param::transformer);
}

juce::AudioProcessorValueTreeState::ParameterLayout ShimeCompProcessor::createParameterLayout()
{
    // 範囲と初期値は Issue #36 で決めたもの
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterChoice> (pid (param::mode), "Mode",
                                                              juce::StringArray{"2A", "3A", "76", "76 All"}, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::reduction), "Reduction", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        param::defaultReduction,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return juce::String (juce::roundToInt (v)); })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        pid (param::output), "Output", juce::NormalisableRange<float> (param::outputMinDb, param::outputMaxDb, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float v, int) { return juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::link), "Link", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (pid (param::transformer), "Transformer", false));
    return layout;
}

ShimeCompProcessor::~ShimeCompProcessor()
{
    parameters.removeParameterListener (param::link, this);
}

void ShimeCompProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    // 値を変えたスレッド (オーディオスレッドのこともある) でそのまま呼ばれる。LinkGain::sync は確保・ロックをしない
    if (parameterID == param::link)
    {
        const auto m = static_cast<shime::dsp::Mode> (juce::jlimit (0, shime::dsp::numModes - 1, juce::roundToInt (mode->load())));
        linkGain.sync (newValue > 0.5f, m, reduction->load());
    }
}

float ShimeCompProcessor::syncLinkMakeupDb() noexcept
{
    const auto m = static_cast<shime::dsp::Mode> (juce::jlimit (0, shime::dsp::numModes - 1, juce::roundToInt (mode->load())));
    return linkGain.sync (link->load() > 0.5f, m, reduction->load());
}

void ShimeCompProcessor::applyParameters() noexcept
{
    compressor.setMode (static_cast<shime::dsp::Mode> (juce::jlimit (0, shime::dsp::numModes - 1,
                                                                      juce::roundToInt (mode->load()))));
    compressor.setReduction (reduction->load());
    compressor.setOutputDb (output->load());
    compressor.setMakeupDb (syncLinkMakeupDb());
    compressor.setTransformer (transformer->load() > 0.5f);
}

void ShimeCompProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedChannels = juce::jlimit (1, 2, getTotalNumInputChannels());
    // 2 倍 (factor 1)。線形位相の FIR にして、遅延はサンプル単位の整数にそろえる
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        static_cast<size_t> (preparedChannels), 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true,
        true);
    maxBlockSize = juce::jmax (1, samplesPerBlock);
    oversampling->initProcessing (static_cast<size_t> (maxBlockSize));
    setLatencySamples (juce::roundToInt (oversampling->getLatencyInSamples()));

    applyParameters();
    compressor.prepare (sampleRate * 2.0);
    gainReductionDb.store (0.0f);
}

bool ShimeCompProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // モノ / ステレオ (Issue #36)
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void ShimeCompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int channels = juce::jmin (preparedChannels, buffer.getNumChannels());
    for (int c = channels; c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
    if (channels == 0 || oversampling == nullptr || buffer.getNumSamples() == 0)
        return;

    applyParameters();

    juce::dsp::AudioBlock<float> whole (buffer.getArrayOfWritePointers(), static_cast<size_t> (channels),
                                        static_cast<size_t> (buffer.getNumSamples()));
    // prepareToPlay で伝えられた大きさを超えるブロックが来ても、オーバーサンプリングの用意した長さに収めて分けて処理する
    for (int start = 0; start < buffer.getNumSamples(); start += maxBlockSize)
    {
        const int n = juce::jmin (maxBlockSize, buffer.getNumSamples() - start);
        auto block = whole.getSubBlock (static_cast<size_t> (start), static_cast<size_t> (n));
        auto up = oversampling->processSamplesUp (block);
        std::array<float*, 2> ch{up.getChannelPointer (0), channels > 1 ? up.getChannelPointer (1) : nullptr};
        compressor.process (ch.data(), channels, static_cast<int> (up.getNumSamples()));
        oversampling->processSamplesDown (block);
    }

    gainReductionDb.store (compressor.reductionDb());
}

juce::AudioProcessorEditor* ShimeCompProcessor::createEditor()
{
    return new ShimeCompEditor (*this);
}

juce::Point<int> ShimeCompProcessor::getEditorSize() const
{
    const juce::ScopedLock lock (editorSizeLock);
    return {editorWidth, editorHeight};
}

void ShimeCompProcessor::setEditorSize (int width, int height)
{
    const juce::ScopedLock lock (editorSizeLock);
    editorWidth = width;
    editorHeight = height;
}

void ShimeCompProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = parameters.copyState().createXml())
    {
        {
            const juce::ScopedLock lock (editorSizeLock);
            xml->setAttribute (editorWidthAttr, editorWidth);
            xml->setAttribute (editorHeightAttr, editorHeight);
        }
        syncLinkMakeupDb();
        const auto lg = linkGain.get();
        xml->setAttribute (linkValueAttr, static_cast<double> (lg.value));
        xml->setAttribute (linkOnAttr, lg.on != 0);
        copyXmlToBinary (*xml, destData);
    }
}

void ShimeCompProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    {
        const juce::ScopedLock lock (editorSizeLock);
        editorWidth = clampEditorWidth (xml->getIntAttribute (editorWidthAttr, defaultEditorWidth));
        editorHeight = juce::roundToInt (editorWidth * static_cast<double> (defaultEditorHeight) / defaultEditorWidth);
    }
    const shime::dsp::LinkGain::State lg{static_cast<float> (xml->getDoubleAttribute (linkValueAttr, 0.0)),
                                         xml->getBoolAttribute (linkOnAttr, true) ? 1u : 0u};
    xml->removeAttribute (editorWidthAttr);
    xml->removeAttribute (editorHeightAttr);
    xml->removeAttribute (linkValueAttr);
    xml->removeAttribute (linkOnAttr);
    parameters.replaceState (juce::ValueTree::fromXml (*xml));
    // 保存した持ち上げ量をそのまま戻す (Link のパラメータと状態がそろっているので、切り替えとしては扱われない)
    linkGain.set (lg);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShimeCompProcessor();
}
