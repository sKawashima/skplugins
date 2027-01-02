#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <skp_core/skp_core.h>

#include <skp/dsp/dc_blocker.h>
#include <skp/dsp/loudness_match.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

/**
    HOMURA Saturator (Issue #35)。Drive で持ち上げた音を、Analog (トランジスタ・卓風) と Tube (真空管風) の曲線を
    Character の割合で混ぜたものに通す。LINK が ON なら、歪ませる前と後の聴こえる音量 (K 特性) を 1 秒の時定数で追い、
    後を前にそろえる (素材の音量によらない)。そのあとに Output。
    歪みは 8 倍のオーバーサンプリングで計算し (FIR・標準品質)、遅延は DAW に報告する。
    高品質の FIR は遅延が半端で、JUCE が整数にするために足すフィルターが高域ほど遅延を縮めるので使わない
    (原音と並べて混ぜると 10 kHz 以上が打ち消し合った)。標準品質の FIR は遅延がもとから整数
*/
class HomuraSaturatorProcessor final : public juce::AudioProcessor
{
public:
    HomuraSaturatorProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;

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

    /**
        直流を取り除くフィルターの境目 (Hz)。5 Hz だと 30 Hz で -0.11 dB 下がり、音質評価の基準
        (30 Hz〜20 kHz で ±0.1 dB) を外れるので 3 Hz にする (30 Hz で -0.04 dB)
    */
    static constexpr double dcCutoffHz = 3.0;

    /** LINK が掛けている倍率 (LINK が OFF でも、ON にしたら掛ける倍率を追い続けている)。画面の曲線に使う */
    float getLinkGain() const noexcept { return linkGain.load (std::memory_order_relaxed); }

    // ---- 画面の大きさ (プラグインの状態に保存する。Issue #35) ----

    static constexpr int defaultEditorWidth = 900, defaultEditorHeight = 480;
    static constexpr int minEditorWidth = 675, maxEditorWidth = 1800;
    juce::Point<int> getEditorSize() const;
    void setEditorSize (int width, int height);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void processActive (juce::AudioBuffer<float>& buffer);
    void processChunk (juce::dsp::AudioBlock<float> block);
    /** バイパス用の遅延に入力を入れる。replace なら、buffer を遅らせた入力に置き換える */
    void runBypassDelay (juce::AudioBuffer<float>& buffer, bool replace) noexcept;

    static constexpr int oversamplingFactorLog2 = 3; // 8 倍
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
    /** 1 チャンクぶんの、サンプルごとのパラメータ (左右で同じ値を使うため、先に並べておく) */
    std::vector<float> driveBuf, mixBuf;

    // 元のレートで動かす
    skp::dsp::LoudnessMatch loudnessMatch;            // LINK の倍率 (入力と出力の音量を追う)
    juce::SmoothedValue<float> linkAmount{1.0f};      // LINK の ON / OFF を切り替えるときに、倍率をなめらかに入れる
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outputGain{1.0f};
    std::atomic<float> linkGain{1.0f};

    std::array<skp::dsp::DcBlocker, 2> dcBlockers;

    /**
        入力の写しを、歪ませずに同じオーバーサンプリングに通すもの (LINK と表示で出力と比べる)。遅延だけでなく、元のレートに戻すときの
        フィルターの削り方 (ナイキストの近くの高域) も出力とそろうので、入力と出力の差が歪みで生まれた成分だけになる
    */
    std::unique_ptr<juce::dsp::Oversampling<float>> referenceOversampling;
    juce::AudioBuffer<float> referenceInput; // 1 チャンクぶんの、歪ませない入力の写し (チャンネルごと)

    /** バイパス中に、報告した遅延と同じだけ遅らせるもの */
    std::array<std::vector<float>, 2> bypassDelay;
    int bypassPosition = 0;
    juce::AudioBuffer<float> bypassScratch; // バイパス中に裏で処理を回すための作業場所

    std::atomic<float> inputPeak{0.0f};

    mutable juce::CriticalSection editorSizeLock;
    int editorWidth = defaultEditorWidth, editorHeight = defaultEditorHeight;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomuraSaturatorProcessor)
};
