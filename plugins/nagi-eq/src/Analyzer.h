#pragma once

#include "AnalyzerTap.h"

#include <skp/dsp/band_power.h>

#include <juce_dsp/juce_dsp.h>

#include <memory>
#include <vector>

namespace nagi
{

/**
    アナライザーの計算 (UI スレッドで動かす)。

    直近の信号を FFT し、表示する点ごとに、その点を中心とする 1/24 オクターブ帯域のパワーを求める
    (skp::dsp::FractionalOctaveBands)。ピンクノイズはオクターブあたりのエネルギーが一定なので、
    帯域のパワーは周波数によらず同じになり、水平に見える (FFT のビンごとに見たときの -3 dB/oct を、
    帯域幅が周波数に比例する分の +3 dB/oct が打ち消す)。
    値は dBFS で返す。帯域に収まる 0 dBFS のサイン波は 0 dB になる。帯域が FFT のビンより狭い低域
    (48 kHz で約 200 Hz 以下) では、ピンクノイズが水平になるのを優先するので、サイン波は低めに出る
*/
class Analyzer
{
public:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr float floorDb = -120.0f;

    Analyzer();

    /** 表示する点の周波数を決める。点の数か範囲が変わったときに呼ぶ */
    void setDisplayFrequencies (std::vector<float> freqs, double sampleRate);

    /** tap から直近の信号を読み、表示する値を更新する。新しい信号が無ければ何もしない */
    void update (const AnalyzerTap& tap);

    /** 最大値を残す値を消す */
    void resetPeak();

    /** 最大値を残すかどうか。オフにすると、残した値を消し、オフのあいだは残さない */
    void setPeakHold (bool shouldHold);

    const std::vector<float>& levels() const noexcept { return smoothedDb; }
    const std::vector<float>& peaks() const noexcept { return peakDb; }

private:
    juce::dsp::FFT fft{fftOrder};
    juce::dsp::WindowingFunction<float> window{static_cast<size_t> (fftSize), juce::dsp::WindowingFunction<float>::hann,
                                               false};
    std::vector<float> fftData = std::vector<float> (2 * fftSize, 0.0f);

    std::vector<float> displayFreqs;
    std::unique_ptr<skp::dsp::FractionalOctaveBands> bands;
    /** ビンごとのパワー (0 dBFS のサイン波が中心のビンで 1) */
    std::vector<float> binPower = std::vector<float> (fftSize / 2 + 1, 0.0f);
    bool holdPeaks = true;
    double bandsSampleRate = 0.0;
    std::vector<double> smoothedPower;
    std::vector<float> smoothedDb, peakDb;
    std::uint32_t lastWritten = 0;
};

} // namespace nagi
