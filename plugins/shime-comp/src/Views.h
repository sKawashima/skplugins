#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace shime
{

/**
    Reduction と Output のつまみ。円弧で値を示し、下にラベルと値を描く。
    bipolar のときは 0 (真ん中) から円弧を伸ばす (Output)。
    extra が 0 より大きいときは、値の先にその分を黄色で足し、針もその先を指す (Link が自動で足す分。Issue #36)
*/
class Knob final : public juce::Slider
{
public:
    Knob (juce::String label, bool bipolar);

    void paint (juce::Graphics&) override;
    void setKnobDiameter (float d) { knobDiameter = d; }
    void setAccent (juce::Colour c);

    /** 値の先に黄色で足す量 (値の単位)。返す値が 0 のときは描かない */
    std::function<double()> extra;
    /** 値の表示。省略すると getTextFromValue */
    std::function<juce::String()> valueText;
    /** 値の下に小さく出す文字 (黄色)。空なら出さない */
    std::function<juce::String()> note;

private:
    juce::String label;
    bool bipolar;
    float knobDiameter = 110.0f;
    juce::Colour accent;
};

/**
    GR だけを示す VU メーター (Issue #36)。目盛りは実機の VU と同じ配置 (-20〜+3、0 の右は赤い帯)。
    針は 0 で止まり、圧縮するほど左へ振れる。針の動きは VU の規格と同じく、300 ms で 99% に届く 2 次の動き
*/
class VuMeter final : public juce::Component
{
public:
    /** タイマーから呼ぶ。今の沈み量 (dB、0 以上) と、前の呼び出しからの時間 (秒) */
    void update (float reductionDb, double seconds);
    void paint (juce::Graphics&) override;

private:
    /** 目盛りの位置 (0..1)。VU は電圧に比例するので、dB の位置は 10^(dB/20) で決まり、+3 が右端 */
    static float positionFor (float db);

    float position = positionFor (0.0f), velocity = 0.0f;
};

/** 上の並びのボタン (モードの切り替えと、Transformer / Link のオン / オフ) */
class PillButton final : public juce::Button
{
public:
    enum class Style
    {
        segment, ///< モードの切り替え。選ばれているものをアクセントで塗る
        outline, ///< Transformer。オンのときアクセントで塗る
        link,    ///< Link。オンのとき黄色で塗る
    };

    PillButton (juce::String text, Style style);
    void setAccent (juce::Colour c);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Style style;
    juce::Colour accent;
};

} // namespace shime
