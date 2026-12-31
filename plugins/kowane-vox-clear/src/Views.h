#pragma once

#include "Taps.h"

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace kowane
{

/** ノブの見た目 (NAGI EQ と同じ形: 地の円・値の円弧・針) */
class KnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos, float startAngle,
                           float endAngle, juce::Slider&) override;
};

/** ノブと、その下のラベル・値。ラベルと値も一緒に描くので、値が変わると自分で描き直す */
class Knob final : public juce::Slider
{
public:
    explicit Knob (juce::String label);
    void paint (juce::Graphics&) override;
    /** ノブの円の直径 (残りの下側にラベルと値を描く) */
    void setKnobDiameter (float d) { knobDiameter = d; }

private:
    juce::String label;
    float knobDiameter = 60.0f;
};

/** 各処理のオン / オフ (丸いスイッチ) */
class PillToggle final : public juce::Button
{
public:
    PillToggle();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** AUTO GAIN のオン / オフ (点と文字) */
class ChipToggle final : public juce::Button
{
public:
    explicit ChipToggle (juce::String text);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/**
    実際の音のスペクトル。BEFORE と AFTER を重ね、そのあいだ (その処理で削った分) を朱で塗る (Issue #20)。
    縦軸は -90 – -20 dB、0.2 秒ほど前の形を残してちらつきを抑える
*/
class SpectrumView final : public juce::Component
{
public:
    SpectrumView (const SpectrumTap& tap, SpectrumTap::Stream before, SpectrumTap::Stream after, float minHz,
                  float maxHz, juce::String minLabel, juce::String maxLabel);

    /** 縦の点線を引く周波数 (ハイパスのカット)。返す値が 0 以下なら引かない */
    std::function<float()> markerHz;
    /** 上端に細い帯で示す範囲 (De-esser が見る 4–12 kHz)。幅が 0 なら出さない */
    juce::Range<float> bandHz;

    /** タイマーから呼ぶ。直近の信号から形を計算し直す */
    void update (double sampleRate);
    void paint (juce::Graphics&) override;

private:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numPoints = 96;
    static constexpr float minDb = -90.0f, maxDb = -20.0f;

    void analyse (SpectrumTap::Stream s, double sampleRate, std::vector<float>& smoothed);
    float xFor (float hz) const;
    float yFor (float db) const;

    const SpectrumTap& tap;
    SpectrumTap::Stream beforeStream, afterStream;
    float minHz, maxHz;
    juce::String minLabel, maxLabel;

    juce::dsp::FFT fft{fftOrder};
    juce::dsp::WindowingFunction<float> window{static_cast<size_t> (fftSize), juce::dsp::WindowingFunction<float>::hann,
                                               false};
    std::vector<float> fftData = std::vector<float> (static_cast<std::size_t> (fftSize) * 2);
    float windowSum = 0.0f;
    std::vector<float> before = std::vector<float> (numPoints, minDb), after = std::vector<float> (numPoints, minDb);
};

/**
    直近 4 秒の波形。AFTER を白で描き、BEFORE からはみ出した分 (その処理で削った分) を朱で描く (Issue #20)。
    縦軸は dB 目盛りの -60–0 dBFS で、上下に対称に描く
*/
class WaveView final : public juce::Component
{
public:
    enum class Source
    {
        gate,
        comp
    };
    WaveView (const WaveTap& tap, Source source);

    void update();
    void paint (juce::Graphics&) override;

private:
    const WaveTap& tap;
    Source source;
    std::array<WaveTap::Column, WaveTap::columns> columns{};
};

/** IN / OUT のピークメーター (-60–0 dBFS) */
class LevelMeter final : public juce::Component
{
public:
    LevelMeter (PeakMeter& meter, juce::String label);
    void update();
    void paint (juce::Graphics&) override;

private:
    PeakMeter& meter;
    juce::String label;
    float levelDb = -100.0f;
};

} // namespace kowane
