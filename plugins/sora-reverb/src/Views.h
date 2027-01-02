#pragma once

#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

/** SORA Reverb の画面の部品。色は、エディターが持つ今の天気の色 (theme::Colours) を参照する */
namespace sora
{

/**
    つまみ。大 (Mix・X) は輪の中に値とラベルを描き、小 (細かいつまみ) は輪の下に値とラベルを描く。
    小のつまみは、X を上乗せしたあとの実際に効く値を、外側の細い輪で示す (Issue #48)
*/
class Knob final : public juce::Slider
{
public:
    enum class Size
    {
        big,
        small
    };

    Knob (juce::String label, Size size, const theme::Colours& colours);
    void paint (juce::Graphics&) override;

    /** 表示の値の書き方 */
    std::function<juce::String (double)> valueText;
    /** 実際に効く値の位置 (0〜1)。負なら外側の輪を描かない */
    float effectiveProportion = -1.0f;

    void setLabel (juce::String l)
    {
        label = std::move (l);
        setTitle (label);
    }

private:
    juce::String label;
    Size size;
    const theme::Colours& colours;
};

/** 3 つから 1 つを選ぶ横並び (Character・Shape)。AudioParameterChoice につなぐ */
class ChoiceRow final : public juce::Component
{
public:
    ChoiceRow (juce::RangedAudioParameter& parameter, const theme::Colours& colours);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    const theme::Colours& colours;
    juce::StringArray choices;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

/** オン / オフの枠のボタン (Freeze・Sync) */
class ToggleBox final : public juce::Button
{
public:
    ToggleBox (juce::String text, const theme::Colours& colours);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const theme::Colours& colours;
};

/** 左の列の天気の一覧。押すと onPick(番号) を呼ぶ。上下の矢印キーでも選べる */
class WeatherList final : public juce::Component
{
public:
    explicit WeatherList (const theme::Colours& colours);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** 行の高さ (px)。エディターが、今の倍率から決める */
    void setRowHeight (float h);
    float getRowHeight() const noexcept { return rowHeight; }
    void setSelected (int index);

    std::function<void (int)> onPick;

private:
    const theme::Colours& colours;
    float rowHeight = 25.0f;
    int selected = -1;
    int hovered = -1;
};

} // namespace sora
