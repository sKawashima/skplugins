#pragma once

#include "EqGraph.h"
#include "PluginProcessor.h"

#include <skp_ui/skp_ui.h>

namespace nagi
{

/** NAGI EQ の見た目。共通の LookAndFeel に、ノブと右クリックメニューの描画を足す */
class NagiLookAndFeel final : public skp::ui::LookAndFeel
{
public:
    NagiLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float startAngle,
                           float endAngle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
};

/** 横に並んだ選択肢のうち 1 つを選ぶ部品 (Pre / Post / Both、縦軸の範囲) */
class SegmentedControl final : public juce::Component
{
public:
    explicit SegmentedControl (juce::StringArray labels);

    void setSelected (int index);
    int getSelected() const noexcept { return selectedIndex; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::StringArray labels;
    int selectedIndex = 0;
};

/** オン/オフを切り替えるチップ (Peak hold) */
class ToggleChip final : public juce::Component
{
public:
    explicit ToggleChip (juce::String text);

    void setOn (bool);
    bool isOn() const noexcept { return on; }
    std::function<void (bool)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::String text;
    bool on = false;
};

} // namespace nagi

class NagiEqEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NagiEqEditor (NagiEqProcessor&);
    ~NagiEqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    float scale() const;
    void setUiState (const juce::Identifier&, const juce::var&);

    NagiEqProcessor& nagiProcessor;
    bool constructed = false;
    nagi::NagiLookAndFeel lookAndFeel;

    nagi::SegmentedControl analyzerMode{{"Pre", "Post", "Both"}};
    nagi::SegmentedControl rangeControl{
        {juce::String::fromUTF8 ("±12"), juce::String::fromUTF8 ("±24"), juce::String::fromUTF8 ("±30")}};
    nagi::ToggleChip peakHold{"Peak hold"};
    juce::Slider outputGain{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox};
    juce::AudioProcessorValueTreeState::SliderAttachment outputGainAttachment;
    nagi::EqGraph graph;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NagiEqEditor)
};
