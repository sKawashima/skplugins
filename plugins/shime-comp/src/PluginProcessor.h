#pragma once

#include "core/Compressor.h"
#include "core/LinkGain.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

/**
    SHIME Comp (Issue #36)。2A / 3A / 76 / 76 All をモードで切り替えるコンプ。
    操作は Reduction と Output だけ。Link がオンのあいだは、Reduction で沈む分だけ自動で持ち上げて音量を保つ (LinkGain)。
    処理は常に 2 倍のオーバーサンプリングで行い、その遅延を DAW に報告する
*/
class ShimeCompProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    ShimeCompProcessor();
    ~ShimeCompProcessor() override;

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

    /** 画面の大きさ (プラグインの状態に保存する。Issue #36)。縦横比は 760:400 で固定 */
    static constexpr int defaultEditorWidth = 760, defaultEditorHeight = 400;
    static constexpr int minEditorWidth = 570, maxEditorWidth = 1520;
    juce::Point<int> getEditorSize() const;
    void setEditorSize (int width, int height);

    juce::AudioProcessorValueTreeState parameters;

    /** Link の切り替えを反映して、今の持ち上げ量 (dB) を返す。どのスレッドから呼んでもよい (確保・ロックをしない) */
    float syncLinkMakeupDb() noexcept;

    /** VU に出す沈み量 (dB、0 以上)。ブロックの終わりの値 */
    std::atomic<float> gainReductionDb{0.0f};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void applyParameters() noexcept;
    /** Link が変わったその時点の Reduction・モードで、持ち上げ量の引き継ぎを反映する (あとで Reduction を動かした分を混ぜない) */
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    mutable juce::CriticalSection editorSizeLock;
    int editorWidth = defaultEditorWidth, editorHeight = defaultEditorHeight;

    std::atomic<float>* mode = nullptr;
    std::atomic<float>* reduction = nullptr;
    std::atomic<float>* output = nullptr;
    std::atomic<float>* link = nullptr;
    std::atomic<float>* transformer = nullptr;

    shime::dsp::Compressor compressor;
    shime::dsp::LinkGain linkGain;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int preparedChannels = 0, maxBlockSize = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShimeCompProcessor)
};
