#pragma once

#include "PluginProcessor.h"

#include <skp_ui/skp_ui.h>

class SkTemplateEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SkTemplateEditor (SkTemplateProcessor&);
    ~SkTemplateEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    skp::ui::LookAndFeel lookAndFeel;
    juce::Slider gainSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label gainLabel { {}, "Gain" };
    juce::AudioProcessorValueTreeState::SliderAttachment gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SkTemplateEditor)
};
