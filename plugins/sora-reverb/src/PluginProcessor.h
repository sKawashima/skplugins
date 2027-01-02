#pragma once

#include "Parameters.h"
#include "dsp/Engine.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <atomic>

/**
    SORA Reverb (Issue #48)。天気 (プリセット) を選ぶと、Character・Shape・細かいつまみ・X がその天気の値になる。
    Mix は天気で変わらない。天気の名前と「いじった」の印はプラグインの状態に保存する (自動化できるパラメータではない)
*/
class SoraReverbProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    SoraReverbProcessor();
    ~SoraReverbProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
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
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** 天気を選ぶ (メッセージスレッドから)。Character・Shape・細かいつまみ・X をその天気の値にし、「いじった」の印を消す */
    void applyWeather (int index);
    /** 今の天気 (-1 は無し) */
    int getWeather() const noexcept { return weather.load(); }
    bool isWeatherModified() const noexcept { return weatherModified.load(); }

    /** つまみ k の、X を上乗せしたあとの値 (画面の外側の輪に出す) */
    float getEffectiveKnob (int k) const;

    /** エディターの大きさ (状態に保存する) */
    juce::Point<int> getEditorSize() const noexcept { return {editorWidth.load(), editorHeight.load()}; }
    void setEditorSize (int w, int h) noexcept
    {
        editorWidth = w;
        editorHeight = h;
    }
    static constexpr int defaultEditorWidth = 900;
    static constexpr int minEditorWidth = 720;
    static constexpr int maxEditorWidth = 1620;

    /** 残響の出力の大きさ (画面の尾の絵を動かす)。読むと 0 に戻る */
    float takeWetPeak() noexcept { return wetPeak.exchange (0.0f); }

    juce::AudioProcessorValueTreeState parameters;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void parameterChanged (const juce::String& id, float value) override;
    /** 天気が決める値のパラメータ (Character・Shape・X・細かいつまみ) の数と ID */
    static constexpr int numWeatherParams = 3 + sora::param::numKnobs;
    static const char* weatherParameterId (int i) noexcept;
    int weatherParameterIndex (const juce::String& id) const noexcept;
    void rememberWeatherValues();

    sora::dsp::EngineSettings readSettings (double bpm) const;

    sora::dsp::Engine engine;
    double currentSampleRate = 48000.0;

    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* xParam = nullptr;
    std::atomic<float>* characterParam = nullptr;
    std::atomic<float>* shapeParam = nullptr;
    std::atomic<float>* freezeParam = nullptr;
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* noteParam = nullptr;
    std::array<std::atomic<float>*, sora::param::numKnobs> knobParams{};

    /** 細かいつまみと Mix のなめらかな変化 (約 50 ms) */
    std::array<juce::SmoothedValue<float>, sora::param::numKnobs> smoothed;
    juce::SmoothedValue<float> mixSmoothed;
    juce::SmoothedValue<double> predelaySmoothed;
    bool predelayNeedsReset = true;

    std::atomic<int> weather{-1};
    std::atomic<bool> weatherModified{false};
    /** 天気を選んでいる / 状態を戻しているあいだは、パラメータの変化を「いじった」と見なさない */
    std::atomic<int> applyingWeather{0};
    /** 最後に見た、天気が決めるパラメータの値 (同じ値の通知で「いじった」にしないため) */
    std::array<std::atomic<float>, numWeatherParams> lastWeatherValues{};

    std::atomic<int> editorWidth{defaultEditorWidth};
    std::atomic<int> editorHeight{0};
    std::atomic<float> wetPeak{0.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoraReverbProcessor)
};
