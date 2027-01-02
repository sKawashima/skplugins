#pragma once

#include "PluginProcessor.h"
#include "Views.h"

/**
    画面 (Issue #35 の決定案 2B: 曲線 + スペクトル + 倍音バー・琥珀)。
    左上に入出力の曲線と SAT、右上にピンクノイズが水平に見えるスペクトル (歪みで生まれた成分を琥珀で塗る)、
    左下に倍音バー、下に DRIVE と CHARACTER の大きいノブ、小さい OUTPUT と LINK
*/
class HomuraSaturatorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HomuraSaturatorEditor (HomuraSaturatorProcessor&);
    ~HomuraSaturatorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    /** 設計の座標 (900 × 480) を今の大きさに直す */
    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;

    HomuraSaturatorProcessor& owner;
    homura::Readout readout;
    float displayPeak = 0.0f;

    homura::Knob driveKnob{"DRIVE", homura::Knob::Style::fromStart};
    homura::Knob characterKnob{"CHARACTER", homura::Knob::Style::fromStart};
    homura::Knob outputKnob{"OUTPUT", homura::Knob::Style::fromCentre};
    homura::LinkButton linkButton;

    homura::CurveView curveView{readout};
    homura::SpectrumView spectrumView;
    homura::HarmonicsView harmonicsView{readout};

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<ButtonAttachment> linkAttachment;

    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomuraSaturatorEditor)
};
