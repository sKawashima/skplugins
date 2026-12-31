#pragma once

#include "RainbowBackground.h"

#include <juce_audio_utils/juce_audio_utils.h>

// 音は素通しで、DAW の再生位置とテンポをエディターに渡すだけの表示用プラグイン。パラメータは持たない
class BeatGifProcessor final : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    BeatGifProcessor();

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // 状態はファイルのパス・透過部分の背景・ウィンドウのサイズだけ。GIF の中身は保存しない (Issue #7)
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // 最後に受け取った再生位置 (4 分音符を 1 とする拍) とテンポ。オーディオスレッドが書き、エディターが読む
    double getPpqPosition() const { return ppqPosition.load (std::memory_order_relaxed); }
    double getBpm() const { return bpm.load (std::memory_order_relaxed); }

    juce::String getGifPath() const;
    // パスを変え、ChangeBroadcaster でエディターに知らせる
    void setGifPath (const juce::String& path);

    rainbow::Mode getBackgroundMode() const;
    void setBackgroundMode (rainbow::Mode mode);

    juce::Rectangle<int> getEditorSize() const;
    void setEditorSize (int width, int height);

    static constexpr int defaultEditorSize = 400;
    static constexpr int minEditorSize = 100;
    static constexpr int maxEditorSize = 2000;

private:
    std::atomic<double> ppqPosition{0.0};
    // DAW がテンポを渡さない間 (Standalone など) に使う値
    std::atomic<double> bpm{120.0};

    // setStateInformation はメッセージスレッド以外から呼ばれることがあるので、ロックで守る
    // (オーディオスレッドは触らない)
    mutable juce::CriticalSection stateLock;
    juce::String gifPath;
    rainbow::Mode backgroundMode = rainbow::defaultMode;
    int editorWidth = defaultEditorSize;
    int editorHeight = defaultEditorSize;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatGifProcessor)
};
