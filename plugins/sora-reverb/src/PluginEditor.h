#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include "Views.h"

#include <array>
#include <memory>

/**
    画面 (Issue #48 で決めた案 A「夜空」)。
    上の帯にロゴと今の天気、左の列に天気の一覧、真ん中に大きい Mix とひと回り小さい X と残響の尾の絵、
    右の列に Character・Shape・Freeze・Sync と 11 個のつまみ。色は天気ごとに変わる
*/
class SoraReverbEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SoraReverbEditor (SoraReverbProcessor&);
    ~SoraReverbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;
    void updateColours();
    void attachPredelay (bool sync);

    SoraReverbProcessor& owner;
    int shownWeather = -2;
    bool shownModified = false;
    bool predelaySynced = false;
    sora::theme::Colours colours;

    sora::WeatherList weatherList{colours};
    juce::Viewport weatherViewport;
    sora::Knob mixKnob{"Mix", sora::Knob::Size::big, colours};
    sora::Knob xKnob{"X", sora::Knob::Size::big, colours};
    sora::ChoiceRow characterRow;
    sora::ChoiceRow shapeRow;
    sora::ToggleBox freezeButton{juce::String (juce::CharPointer_UTF8 ("\xe2\x9d\x84 Freeze")), colours};
    sora::ToggleBox syncButton{"Sync", colours};
    std::array<std::unique_ptr<sora::Knob>, sora::param::numKnobs> knobs;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<SliderAttachment> predelayAttachment;
    std::unique_ptr<ButtonAttachment> freezeAttachment, syncAttachment;

    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoraReverbEditor)
};
