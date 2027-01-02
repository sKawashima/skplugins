#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <skp_core/skp_core.h>

#include <skp/dsp/dc_blocker.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

/**
    HOMURA Saturator (Issue #35)。Drive で持ち上げた音を、Analog (トランジスタ・卓風) と Tube (真空管風) の曲線を
    Character の割合で混ぜたものに通す。LINK が ON なら、Drive と Character から決まる固定の量だけ下げて、
    基準の音 (-18 dBFS) の音量をそろえる。そのあとに Output。
    歪みは 4 倍のオーバーサンプリングで計算し (FIR・整数の遅延)、遅延は DAW に報告する
*/
class HomuraSaturatorProcessor final : public juce::AudioProcessor
{
public:
    HomuraSaturatorProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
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

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;

    // ---- 画面へ渡すもの ----

    enum TapStream
    {
        tapInput,  // 入力 (左右の平均)。出力と時刻と帯域がそろうよう、歪ませずに同じオーバーサンプリングに通したもの
        tapOutput, // 出力 (左右の平均)。直流を取り除く前
        numTapStreams
    };
    /** スペクトル用。入力と出力を同じ時刻のサンプルとして渡す */
    skp::core::SignalTap<numTapStreams> tap;

    /** 入力のピーク (Drive の前、左右の大きい方)。オーディオスレッドが大きい方を残し、画面が読んで 0 に戻す */
    float takeInputPeak() noexcept { return inputPeak.exchange (0.0f, std::memory_order_relaxed); }

    std::atomic<double> currentSampleRate{44100.0};

    // ---- 画面の大きさ (プラグインの状態に保存する。Issue #35) ----

    static constexpr int defaultEditorWidth = 900, defaultEditorHeight = 480;
    static constexpr int minEditorWidth = 675, maxEditorWidth = 1800;
    juce::Point<int> getEditorSize() const;
    void setEditorSize (int width, int height);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void processChunk (juce::dsp::AudioBlock<float> block);

    static constexpr int oversamplingFactorLog2 = 2; // 4 倍
    static constexpr int oversamplingFactor = 1 << oversamplingFactorLog2;

    std::atomic<float>* driveDb = nullptr;
    std::atomic<float>* character = nullptr;
    std::atomic<float>* outputDb = nullptr;
    std::atomic<float>* link = nullptr;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxChunk = 0;
    int latency = 0;

    // オーバーサンプリングしたレートで動かす (パラメータを変えたときのノイズを防ぐ)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> driveGain{1.0f};
    juce::SmoothedValue<float> characterMix{0.5f};
    juce::SmoothedValue<float> postGain{1.0f}; // LINK の補正 × Output
    /** 1 チャンクぶんの、サンプルごとのパラメータ (左右で同じ値を使うため、先に並べておく) */
    std::vector<float> driveBuf, mixBuf, gainBuf;

    /** LINK の補正量を計算し直すかどうかの判定用 (Drive と Character が変わったときだけ計算する) */
    float lastDriveDb = -1.0f, lastCharacter = -1.0f;
    double linkGainValue = 1.0;

    std::array<skp::dsp::DcBlocker, 2> dcBlockers;

    /**
        表示用の入力を、歪ませずに同じオーバーサンプリングに通すもの。遅延だけでなく、元のレートに戻すときの
        フィルターの削り方 (ナイキストの近くの高域) も出力とそろうので、入力と出力の差が歪みで生まれた成分だけになる
    */
    std::unique_ptr<juce::dsp::Oversampling<float>> referenceOversampling;
    std::vector<float> monoInput; // 1 チャンクぶんの入力 (左右の平均)

    std::atomic<float> inputPeak{0.0f};

    mutable juce::CriticalSection editorSizeLock;
    int editorWidth = defaultEditorWidth, editorHeight = defaultEditorHeight;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomuraSaturatorProcessor)
};
