#pragma once

#include "PluginProcessor.h"
#include "Views.h"

/**
    画面 (Issue #20 の決定案: 横一列のストリップ・朱)。
    4 つの処理を信号の順に横に並べ、右端に IN / OUT のメーターと出力ゲイン。
    各処理の上に、実際の音の BEFORE (朱) と AFTER (白) を重ねて、どれがどれだけ効いているかを見せる
*/
class KowaneVoxClearEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KowaneVoxClearEditor (KowaneVoxClearProcessor&);
    ~KowaneVoxClearEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    /** 設計の座標 (1000 × 440) を今の大きさに直す */
    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;

    KowaneVoxClearProcessor& owner;
    kowane::KnobLookAndFeel knobLookAndFeel;

    kowane::PillToggle hpToggle, gateToggle, deessToggle, compToggle;
    kowane::ChipToggle autoGainToggle{"AUTO GAIN"};
    kowane::Knob hpFreqKnob{"FREQ"}, gateThresholdKnob{"THRESH"}, deessAmountKnob{"AMOUNT"},
        peakReductionKnob{"PEAK RED."}, outputGainKnob{"GAIN"};

    kowane::SpectrumView hpView, deessView;
    kowane::WaveView gateView, compView;
    kowane::LevelMeter inputMeter, outputMeter;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;

    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KowaneVoxClearEditor)
};
