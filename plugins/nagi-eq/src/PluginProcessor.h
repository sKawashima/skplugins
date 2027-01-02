#pragma once

#include <skp_core/skp_core.h>
#include "Parameters.h"
#include "Solo.h"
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

    /**
        ソロで聞くバンドの番号 (-1 = ソロしていない)。UI が書き、オーディオスレッドが読む。
        パラメータにせず、状態にも保存しない (Issue #41)
    */
    std::atomic<int> soloBand{-1};

    /** バンドの値を追従させる単位 (サンプル)。この長さごとに係数を作り直す */
    static constexpr int subBlock = 32;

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

    /**
        ソロの音の 1 系統。聞くバンドを移すときや段の組み方が変わるときは、もう 1 系統で新しいソロを
        鳴らし始め、古いソロから直接クロスフェードする (あいだに EQ の音へ戻さない)
    */
    struct SoloVoice
    {
        /** 鳴らしているバンド (-1 = 無し) */
        int band = -1;
        skp::dsp::BandSettings settings;
        nagi::core::SoloDesign design;
        /** design を作ったときの settings。ゆっくりした変化の積み重ねも拾うよう、これと比べて作り直す */
        skp::dsp::BandSettings designed;
        /** ソロの音のうち、この系統の割合 (0〜1) */
        float level = 0.0f;
        std::array<std::array<skp::dsp::BiquadState, skp::dsp::maxSections>, 2> filters{};
    };

    /** ソロの、オーディオスレッドだけが触る状態 */
    struct SoloState
    {
        std::array<SoloVoice, 2> voices;
        /** 今聞かせたい系統 (voices の番号)。もう一方は鳴り終わるまで薄くしていく */
        int current = 0;
        // 0 = EQ の音、1 = ソロの音。ソロの入り切りをクロスフェードでつなぐ
        float mix = 0.0f;
    };

    void updateBand (BandState&, const nagi::BandParamPointers&, int numSamples);
    void resetBand (BandState&, const nagi::BandParamPointers&);
    /** 聞くバンドの設定 (有限でない値は fallback の値のまま) */
    skp::dsp::BandSettings soloTarget (int band, const skp::dsp::BandSettings& fallback) const noexcept;
    /** 系統を、バンドの目標の値にそろえて鳴らし始める */
    void startVoice (SoloVoice&, int band, float level);
    void updateVoice (SoloVoice&, int numSamples);
    using DryBlock = std::array<std::array<float, subBlock>, 2>;
    /** バンドを掛けたあとの音を、ソロの音にクロスフェードで差し替える (sub-block 1 つ分) */
    void processSolo (juce::AudioBuffer<float>&, const DryBlock& dry, int start, int n, int numChannels,
                      float fadeStep);

    std::array<BandState, nagi::maxBands> bands;
    SoloState solo;
    std::atomic<float>* outputGainDb = nullptr;
    juce::SmoothedValue<float> outputGain;
    double currentSampleRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NagiEqProcessor)
};
