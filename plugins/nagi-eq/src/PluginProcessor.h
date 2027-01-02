#pragma once

#include <skp_core/skp_core.h>
#include "Parameters.h"
#include "UiState.h"

#include <juce_audio_utils/juce_audio_utils.h>

class NagiEqProcessor final : public juce::AudioProcessor
{
public:
    NagiEqProcessor();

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

    /** 表示の計算に使うサンプルレート。まだ再生の準備をしていないときは 48 kHz とみなす */
    double getDisplaySampleRate() const noexcept;

    juce::AudioProcessorValueTreeState parameters;
    /** 表示の設定。UI はここを読み書きし、状態の保存と読み込みのときにだけツリーに出し入れする */
    nagi::UiSettings uiSettings;
    std::array<nagi::BandParamPointers, nagi::maxBands> bandParams;

    skp::core::SignalTap<1> preTap, postTap;

private:
    /** 1 バンドの、オーディオスレッドだけが触る状態 */
    struct BandState
    {
        // 今の音に使っている値 (目標の値になめらかに近づく)
        double freq = 1000.0, gainDb = 0.0, q = nagi::defaultBellQ;
        skp::dsp::BandType type = skp::dsp::BandType::bell;
        int sections = 2;
        // 0 = 素通し、1 = フィルターを掛けた音。オン/オフ・追加・削除・種類の切り替えをクロスフェードでつなぐ
        float mix = 0.0f;
        bool active = false;
        skp::dsp::BandDesign design;
        std::array<std::array<skp::dsp::BiquadState, skp::dsp::maxSections>, 2> filters{};
    };

    void updateBand (BandState&, const nagi::BandParamPointers&, int numSamples);
    void resetBand (BandState&, const nagi::BandParamPointers&);

    std::array<BandState, nagi::maxBands> bands;
    std::atomic<float>* outputGainDb = nullptr;
    juce::SmoothedValue<float> outputGain;
    double currentSampleRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NagiEqProcessor)
};
