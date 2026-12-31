#pragma once

#include "Taps.h"
#include "core/DeEsser.h"
#include "core/Gate.h"
#include "core/HighPass.h"
#include "core/OptoComp.h"

#include <juce_audio_utils/juce_audio_utils.h>

/**
    KOWANE Vox Clear (Issue #20)。ボーカルの最初に挿す下処理。
    ハイパス (48 dB/oct) → ゲート → De-esser → 光学式コンプ → 出力ゲイン の順に固定
*/
class KowaneVoxClearProcessor final : public juce::AudioProcessor
{
public:
    KowaneVoxClearProcessor();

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
    /** コンプの遅い戻り (最大 2 秒の時定数) とゲートの閉じる時間のぶん、音が止まってからも状態が残る */
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** 画面の大きさ (プラグインの状態に保存する。Issue #20) */
    static constexpr int defaultEditorWidth = 1000, defaultEditorHeight = 440;
    static constexpr int minEditorWidth = 750, maxEditorWidth = 2000;
    juce::Point<int> getEditorSize() const;
    void setEditorSize (int width, int height);

    juce::AudioProcessorValueTreeState parameters;

    // 画面に渡す表示用の信号
    kowane::SpectrumTap spectrumTap;
    kowane::WaveTap waveTap;
    kowane::PeakMeter inputMeter, outputMeter;
    std::atomic<double> currentSampleRate{48000.0};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // 画面の大きさ。parameters.state には入れない (setStateInformation の replaceState が、メッセージスレッド以外から
    // state を差し替えることがあり、エディターがロックなしで触ると競合する)。エディターと状態の保存だけが触り、
    // オーディオスレッドは触らないのでロックで守る
    mutable juce::CriticalSection editorSizeLock;
    int editorWidth = defaultEditorWidth, editorHeight = defaultEditorHeight;

    std::atomic<float>* hpOn = nullptr;
    std::atomic<float>* hpFreq = nullptr;
    std::atomic<float>* gateOn = nullptr;
    std::atomic<float>* gateThreshold = nullptr;
    std::atomic<float>* deessOn = nullptr;
    std::atomic<float>* deessAmount = nullptr;
    std::atomic<float>* compOn = nullptr;
    std::atomic<float>* compPeakReduction = nullptr;
    std::atomic<float>* compAutoGain = nullptr;
    std::atomic<float>* outputGainDb = nullptr;

    std::array<kowane::dsp::HighPass48, 2> highPass{};
    kowane::dsp::Gate gate;
    kowane::dsp::DeEsser deEsser;
    kowane::dsp::OptoComp comp;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> hpCutoff;
    juce::SmoothedValue<float> deessAmountSmoothed;
    juce::SmoothedValue<float> outputGain;
    /** 各処理のオン / オフを、切り替えたときに音が切れないよう 10 ms でつなぐ */
    std::array<juce::SmoothedValue<float>, 4> wet{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KowaneVoxClearProcessor)
};
