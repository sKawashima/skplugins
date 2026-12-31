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

    // 再生位置とテンポは、渡されなかったら前の値のままにする。拍子と小節の位置は、渡されたかどうかも渡す
    auto t = lastTransport;
    if (const auto tempo = position->getBpm(); tempo.hasValue() && *tempo > 0.0)
        t.bpm = *tempo;
    if (const auto ppq = position->getPpqPosition())
        t.ppq = *ppq;
    else if (const auto seconds = position->getTimeInSeconds())
        t.ppq = *seconds * t.bpm / 60.0; // Standalone は経過時間だけを渡すので、今のテンポで拍に直す

    const auto signature = position->getTimeSignature();
    t.hasTimeSignature = signature.hasValue();
    if (signature.hasValue())
    {
        t.numerator = signature->numerator;
        t.denominator = signature->denominator;
    }

    const auto lastBarStart = position->getPpqPositionOfLastBarStart();
    t.hasLastBarStart = lastBarStart.hasValue();
    if (lastBarStart.hasValue())
        t.lastBarStart = *lastBarStart;

    // 小節の番号は、DAW が渡せばそれを、渡さなければ小節の頭が進むのを数えて出す
    t.hasBarCount = false;
    if (const auto barCount = position->getBarCount())
    {
        t.hasBarCount = true;
        t.barCount = *barCount;
    }
    else if (t.hasTimeSignature && t.hasLastBarStart)
    {
        t.hasBarCount = true;
        t.barCount = barCounter.update (t.ppq, t.lastBarStart, beatgif::sanitizeMeter ({t.numerator, t.denominator}));
    }

    lastTransport = t;
    publishTransport (t);
}

namespace
{
constexpr int flagTimeSignature = 1, flagLastBarStart = 2, flagBarCount = 4;
}

void BeatGifProcessor::publishTransport (const Transport& t) noexcept
{
    const auto seq = transportSeq.load (std::memory_order_relaxed);
    transportSeq.store (seq + 1, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_release);

    tPpq.store (t.ppq, std::memory_order_relaxed);
    tBpm.store (t.bpm, std::memory_order_relaxed);
    tLastBarStart.store (t.lastBarStart, std::memory_order_relaxed);
    tNumerator.store (t.numerator, std::memory_order_relaxed);
    tDenominator.store (t.denominator, std::memory_order_relaxed);
    tBarCount.store (t.barCount, std::memory_order_relaxed);
    tFlags.store ((t.hasTimeSignature ? flagTimeSignature : 0) | (t.hasLastBarStart ? flagLastBarStart : 0) |
                      (t.hasBarCount ? flagBarCount : 0),
                  std::memory_order_relaxed);

    transportSeq.store (seq + 2, std::memory_order_release);
}

BeatGifProcessor::Transport BeatGifProcessor::getTransport() const
{
    Transport t;
    for (;;)
    {
        const auto before = transportSeq.load (std::memory_order_acquire);
        if ((before & 1u) != 0)
            continue;

        t.ppq = tPpq.load (std::memory_order_relaxed);
        t.bpm = tBpm.load (std::memory_order_relaxed);
        t.lastBarStart = tLastBarStart.load (std::memory_order_relaxed);
        t.numerator = tNumerator.load (std::memory_order_relaxed);
        t.denominator = tDenominator.load (std::memory_order_relaxed);
        t.barCount = tBarCount.load (std::memory_order_relaxed);
        const auto flags = tFlags.load (std::memory_order_relaxed);
        t.hasTimeSignature = (flags & flagTimeSignature) != 0;
        t.hasLastBarStart = (flags & flagLastBarStart) != 0;
        t.hasBarCount = (flags & flagBarCount) != 0;

        std::atomic_thread_fence (std::memory_order_acquire);
        if (transportSeq.load (std::memory_order_relaxed) == before)
            return t;
    }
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
    notifyStateChanged();
    sendChangeMessage();
}

void BeatGifProcessor::notifyStateChanged()
{
    updateHostDisplay (ChangeDetails{}.withNonParameterStateChanged (true));
}

rainbow::Mode BeatGifProcessor::getBackgroundMode() const
{
    const juce::ScopedLock lock (stateLock);
    return backgroundMode;
}

void BeatGifProcessor::setBackgroundMode (rainbow::Mode mode)
{
    {
        const juce::ScopedLock lock (stateLock);
        if (backgroundMode == mode)
            return;
        backgroundMode = mode;
    }
    notifyStateChanged();
}

juce::Rectangle<int> BeatGifProcessor::getEditorSize() const
{
    const juce::ScopedLock lock (stateLock);
    return {editorWidth, editorHeight};
}

void BeatGifProcessor::setEditorSize (int width, int height)
{
    {
        const juce::ScopedLock lock (stateLock);
        const auto w = clampEditorSize (width);
        const auto h = clampEditorSize (height);
        if (editorWidth == w && editorHeight == h)
            return;
        editorWidth = w;
        editorHeight = h;
    }
    notifyStateChanged();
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
