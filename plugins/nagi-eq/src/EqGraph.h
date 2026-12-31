#pragma once

#include "Analyzer.h"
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

/** プラグインの状態 (parameters.state) に保存する、表示の設定の名前 */
namespace ui_state
{
inline const juce::Identifier analyzerMode{"uiAnalyzerMode"};
inline const juce::Identifier rangeIndex{"uiRangeIndex"};
inline const juce::Identifier peakHold{"uiPeakHold"};
inline const juce::Identifier width{"uiWidth"};
inline const juce::Identifier height{"uiHeight"};
} // namespace ui_state

/** EQ の縦軸の範囲 (±dB) の選択肢 */
inline constexpr float rangeChoices[] = {12.0f, 24.0f, 30.0f};

/**
    アナライザーの上に EQ カーブとバンドの点を重ねたグラフ。操作はこの中で完結する。

    - 空いている場所をダブルクリックすると、その周波数・ゲインのベルを足す
    - 点をドラッグすると周波数とゲイン、Shift を押しながらだとゲインだけが変わる
    - 点をダブルクリックすると消す。右クリックで種類・スロープ・オン/オフ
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
    void resetPeaks();

private:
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
    Analyzer preAnalyzer, postAnalyzer;
    std::vector<float> displayFreqs;
    double displaySampleRate = 0.0;

    int selected = -1, hovered = -1;
    Drag drag = Drag::none;
    juce::Point<float> dragOffset;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqGraph)
};

} // namespace nagi
