#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace homura
{

/**
    画面の表示に使う、今の状態 (エディターが 30 Hz で更新し、各表示が読む)。
    値は DAW のパラメータと、入力のピークから作る
*/
struct Readout
{
    /** 入力のピーク (Drive の前。表示用に、ゆっくり下がるようにしたもの) */
    float peak = 0.0f;
    /** Drive の倍率 (リニア) */
    double drive = 1.0;
    /** Character (0 = Analog、1 = Tube) */
    double character = 0.5;
    /** 曲線の後に掛けるゲイン (LINK の補正 × Output。リニア) */
    double postGain = 1.0;
};

/** 描いている大きさ (設計の大きさに対する倍率) */
float scaleOf (const juce::Component&);

/**
    ノブ。外側の輪に値を描き、内側の円に針。下にラベルと値を描く (Issue #35 の画面の案)。
    値を変える操作は上下のドラッグだけ (KOWANE Vox Clear の #33 とそろえる)
*/
class Knob final : public juce::Slider
{
public:
    enum class Style
    {
        fromStart, // 左端から値までを琥珀で塗る (Drive・Character)
        fromCentre // 真ん中から値までを白で塗る (Output)
    };

    Knob (juce::String label, Style style);
    void paint (juce::Graphics&) override;

    /** 輪の半径 (px)。輪は部品の上端から、下にラベルと値を描く */
    void setRingRadius (float r) { ringRadius = r; }
    /** 値の表示を変える (Character の「50 / 50」など) */
    std::function<juce::String (double)> valueText;
    /** 輪の両端の下に小さく出す文字 (Character の ANALOG / TUBE) */
    juce::String startLabel, endLabel;

private:
    juce::String label;
    Style style;
    float ringRadius = 40.0f;
};

/** LINK のオン / オフ (角の丸いボタン。オンで琥珀) */
class LinkButton final : public juce::Button
{
public:
    LinkButton();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/**
    入出力の曲線。Character で形が、Drive で傾きが変わる。
    今の入力のピークの範囲を琥珀の帯で、曲線の上の位置を光る点で示す
*/
class CurveView final : public juce::Component
{
public:
    explicit CurveView (const Readout& r) : readout (r) {}
    void paint (juce::Graphics&) override;

private:
    const Readout& readout;
};

/**
    ピンクノイズが水平に見えるスペクトル (NAGI EQ と同じ計算。libs/skp_core)。
    歪ませる前を細い線、後を琥珀の線で重ね、歪みで新しく生まれた成分 (出力から、入力を音量だけ変えたものを
    引いた残り) のスペクトルを琥珀の面で塗る (Issue #35 の決定)。面が OUT の線に近いほど強くかかっている
*/
class SpectrumView final : public juce::Component
{
public:
    explicit SpectrumView (const skp::core::SignalTap<HomuraSaturatorProcessor::numTapStreams>& tap);
    void resized() override;
    void paint (juce::Graphics&) override;
    /** 新しい信号を読んで計算し直す (エディターのタイマーから呼ぶ) */
    void update (double sampleRate);

    static constexpr float minHz = 20.0f, maxHz = 20000.0f;
    static constexpr float topDb = -6.0f, bottomDb = -90.0f;

private:
    void updateFrequencies (double sampleRate);
    float xFor (float hz) const;
    float yFor (float db) const;

    const skp::core::SignalTap<HomuraSaturatorProcessor::numTapStreams>& tap;
    skp::core::SpectrumAnalyzer inputAnalyzer, outputAnalyzer, addedAnalyzer;
    std::vector<float> freqs;
    std::vector<float> inBuf, outBuf, addedBuf;
    std::uint32_t lastWritten = 0;
    double analyzerRate = 0.0;
    juce::Rectangle<float> plot;
};

/** 倍音 (2–6 倍) の大きさ。今の入力のピークと同じ振幅のサイン波を、今の曲線に通したときの理論値 */
class HarmonicsView final : public juce::Component
{
public:
    explicit HarmonicsView (const Readout& r) : readout (r) {}
    void paint (juce::Graphics&) override;

    static constexpr float bottomDb = -72.0f;

private:
    const Readout& readout;
};

} // namespace homura
