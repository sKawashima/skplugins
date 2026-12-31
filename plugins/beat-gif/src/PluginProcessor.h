#pragma once

#include "RainbowBackground.h"
#include "core/BeatLoop.h"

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

    // オーディオスレッドが最後に受け取った再生位置・テンポ・拍子。エディターが読む
    struct Transport
    {
        double ppq = 0.0;   // 4 分音符を 1 とする拍
        double bpm = 120.0; // DAW がテンポを渡さない間 (Standalone など) に使う値
        bool hasTimeSignature = false;
        int numerator = 4;
        int denominator = 4;
        bool hasLastBarStart = false;
        double lastBarStart = 0.0;
        bool hasBarCount = false;
        std::int64_t barCount = 0;
    };
    Transport getTransport() const;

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
    // Transport の値を、ロックせずに一組そろえて渡す (seqlock)。書くのはオーディオスレッドだけ。
    // seq が奇数の間は書いている途中なので、読む側は読み直す
    void publishTransport (const Transport&) noexcept;
    std::atomic<std::uint32_t> transportSeq{0};
    std::atomic<double> tPpq{0.0}, tBpm{120.0}, tLastBarStart{0.0};
    std::atomic<int> tNumerator{4}, tDenominator{4}, tFlags{0};
    std::atomic<std::int64_t> tBarCount{0};
    Transport lastTransport;        // オーディオスレッドだけが触る
    beatgif::BarCounter barCounter; // オーディオスレッドだけが触る

    // ホストに、パラメータ以外の状態が変わったことを知らせる (保存していない変更として扱わせる)
    void notifyStateChanged();

    // setStateInformation はメッセージスレッド以外から呼ばれることがあるので、ロックで守る
    // (オーディオスレッドは触らない)
    mutable juce::CriticalSection stateLock;
    juce::String gifPath;
    rainbow::Mode backgroundMode = rainbow::defaultMode;
    int editorWidth = defaultEditorSize;
    int editorHeight = defaultEditorSize;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatGifProcessor)
};
