#pragma once

#include <skp_core/skp_core.h>
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace nagi
{

/** アナライザーの表示の切り替え。プラグインの状態に番号で保存する */
enum class AnalyzerMode
{
    pre = 0,
    post = 1,
    both = 2,
};

/** EQ の縦軸の範囲 (±dB) の選択肢 */
inline constexpr float rangeChoices[] = {12.0f, 24.0f, 30.0f};

/**
    アナライザーの上に EQ カーブとバンドの点を重ねたグラフ。操作はこの中で完結する。

    - 右上の「?」にマウスを重ねると、操作の一覧が出る
    - 空いている場所をダブルクリックすると、その周波数・ゲインのベルを足す
    - 点をドラッグすると周波数とゲイン、Shift を押しながらだとゲインだけが変わる
    -
   点をダブルクリックするとオン/オフ。選んだ点の上のボタンでオン/オフと削除。右クリックで種類・スロープ・オン/オフ・削除
    - 下端の棒の両端、または点の上のホイールで Q を変える
*/
class EqGraph final : public juce::Component, private juce::Timer
{
public:
    explicit EqGraph (NagiEqProcessor&);
    ~EqGraph() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** 最大値を残す値を消す (Peak hold をオフにしたとき) */

private:
    /** 選んだ点の上に出すボタン */
    enum class NodeButton
    {
        none,
        power,
        remove,
    };

    enum class Drag
    {
        none,
        node,
        qLow,
        qHigh,
    };

    void timerCallback() override;

    juce::Rectangle<float> plotArea() const;
    float scale() const;
    float freqToX (double f) const;
    double xToFreq (float x) const;
    float gainToY (double db) const;
    double yToGain (float y) const;
    float levelToY (float dbfs) const;
    float range() const;
    AnalyzerMode mode() const;
    bool peakHoldOn() const;

    juce::Point<float> nodePosition (int band) const;
    int hitNode (juce::Point<float>) const;
    Drag hitQHandle (juce::Point<float>) const;
    void paintHelp (juce::Graphics&) const;
    bool nodeButtonsVisible() const;
    juce::Rectangle<float> nodeButtonBounds (NodeButton) const;
    NodeButton hitNodeButton (juce::Point<float>) const;
    void toggleBand (int band);
    juce::Rectangle<float> helpIconBounds() const;
    juce::Rectangle<float> qBarBounds() const;

    juce::RangedAudioParameter* param (int band, BandParam) const;
    float value (int band, BandParam) const;
    void setValue (int band, BandParam, float);
    void beginGesture (int band, BandParam);
    void endGesture (int band, BandParam);

    void addBand (juce::Point<float>);
    void removeBand (int band);
    void showBandMenu (int band);
    void updateDisplayFrequencies();

    NagiEqProcessor& processor;
    skp::core::SpectrumAnalyzer preAnalyzer, postAnalyzer;
    std::vector<float> displayFreqs;
    double displaySampleRate = 0.0;

    int selected = -1, hovered = -1;
    /** 右上の「?」にマウスが重なっているか。重なっているあいだだけ操作の一覧を出す */
    bool helpHovered = false;
    NodeButton hoveredButton = NodeButton::none;
    Drag drag = Drag::none;
    juce::Point<float> dragOffset;
    /** 点をつかんだときのマウスの位置とゲイン。表示の範囲の外のゲインを、つかんだだけで端の値に変えないため */
    juce::Point<float> dragStartPosition;
    float dragStartGain = 0.0f;
    /** このドラッグで一度でも縦に動かしたか。動かしたあとは、元の高さに戻したときもゲインを書く */
    bool dragGainEdited = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqGraph)
};

} // namespace nagi
