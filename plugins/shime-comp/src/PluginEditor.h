#pragma once

#include "PluginProcessor.h"
#include "Views.h"

#include <array>

/**
    画面 (Issue #36 の決定案: A「VU panel」+ Link スイッチ)。
    上にロゴ・モードの切り替え・Transformer、真ん中に GR の VU メーター、左右に Reduction と Output、
    VU の下に Link。モードを切り替えるとアクセントの色が変わり、Link が自動で足した分は Output の弧の黄色で示す
*/
class ShimeCompEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ShimeCompEditor (ShimeCompProcessor&);
    ~ShimeCompEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;

    int currentMode() const;
    float linkMakeupDb() const;
    /** Link を切り替える。切り替えても音量が変わらないよう、自動で足していた分を Output に移す (Issue #36) */
    void toggleLink();
    void setParameter (const char* id, float value);

    ShimeCompProcessor& owner;

    shime::Knob reductionKnob{"Reduction", false}, outputKnob{"Output", true};
    shime::VuMeter vu;
    std::array<shime::PillButton, 4> modeButtons{{{"2A", shime::PillButton::Style::segment},
                                                  {"3A", shime::PillButton::Style::segment},
                                                  {"76", shime::PillButton::Style::segment},
                                                  {"76 All", shime::PillButton::Style::segment}}};
    shime::PillButton transformerButton{"Transformer", shime::PillButton::Style::outline};
    shime::PillButton linkButton{"Link", shime::PillButton::Style::link};

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> reductionAttachment, outputAttachment;
    std::unique_ptr<ButtonAttachment> transformerAttachment;

    int shownMode = -1;
    float shownMakeup = -1.0f;
    double lastTimerSeconds = 0.0;
    bool constructed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShimeCompEditor)
};
