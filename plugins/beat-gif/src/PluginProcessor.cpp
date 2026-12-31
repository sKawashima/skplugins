#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace
{
const juce::Identifier stateTag{"BeatGifState"};
const juce::Identifier versionAttr{"version"};
const juce::Identifier gifPathAttr{"gifPath"};
const juce::Identifier backgroundAttr{"background"};
const juce::Identifier editorWidthAttr{"editorWidth"};
const juce::Identifier editorHeightAttr{"editorHeight"};
constexpr int stateVersion = 1;

int clampEditorSize (int size)
{
    return juce::jlimit (BeatGifProcessor::minEditorSize, BeatGifProcessor::maxEditorSize, size);
}
} // namespace

BeatGifProcessor::BeatGifProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool BeatGifProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void BeatGifProcessor::processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&)
{
    // 入力と出力のチャンネル数は同じ (isBusesLayoutSupported) なので、バッファに触らなければ素通しになる
    auto* playHead = getPlayHead();
    if (playHead == nullptr)
        return;

    const auto position = playHead->getPosition();
    if (!position.hasValue())
        return;

    if (const auto ppq = position->getPpqPosition())
        ppqPosition.store (*ppq, std::memory_order_relaxed);
    if (const auto tempo = position->getBpm(); tempo.hasValue() && *tempo > 0.0)
        bpm.store (*tempo, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* BeatGifProcessor::createEditor()
{
    return new BeatGifEditor (*this);
}

juce::String BeatGifProcessor::getGifPath() const
{
    const juce::ScopedLock lock (stateLock);
    return gifPath;
}

void BeatGifProcessor::setGifPath (const juce::String& path)
{
    {
        const juce::ScopedLock lock (stateLock);
        gifPath = path;
    }
    sendChangeMessage();
}

rainbow::Mode BeatGifProcessor::getBackgroundMode() const
{
    const juce::ScopedLock lock (stateLock);
    return backgroundMode;
}

void BeatGifProcessor::setBackgroundMode (rainbow::Mode mode)
{
    const juce::ScopedLock lock (stateLock);
    backgroundMode = mode;
}

juce::Rectangle<int> BeatGifProcessor::getEditorSize() const
{
    const juce::ScopedLock lock (stateLock);
    return {editorWidth, editorHeight};
}

void BeatGifProcessor::setEditorSize (int width, int height)
{
    const juce::ScopedLock lock (stateLock);
    editorWidth = clampEditorSize (width);
    editorHeight = clampEditorSize (height);
}

void BeatGifProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml (stateTag);
    {
        const juce::ScopedLock lock (stateLock);
        xml.setAttribute (versionAttr, stateVersion);
        xml.setAttribute (gifPathAttr, gifPath);
        xml.setAttribute (backgroundAttr, static_cast<int> (backgroundMode));
        xml.setAttribute (editorWidthAttr, editorWidth);
        xml.setAttribute (editorHeightAttr, editorHeight);
    }
    copyXmlToBinary (xml, destData);
}

void BeatGifProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName (stateTag))
        return;

    {
        const juce::ScopedLock lock (stateLock);
        gifPath = xml->getStringAttribute (gifPathAttr);
        backgroundMode =
            rainbow::fromInt (xml->getIntAttribute (backgroundAttr, static_cast<int> (rainbow::defaultMode)));
        editorWidth = clampEditorSize (xml->getIntAttribute (editorWidthAttr, defaultEditorSize));
        editorHeight = clampEditorSize (xml->getIntAttribute (editorHeightAttr, defaultEditorSize));
    }
    sendChangeMessage();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BeatGifProcessor();
}
