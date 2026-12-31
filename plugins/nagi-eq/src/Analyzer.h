#pragma once

#include "AnalyzerTap.h"

#include <juce_dsp/juce_dsp.h>

#include <vector>

namespace nagi
{

/**
    アナライザーの計算 (UI スレッドで動かす)。

    直近の信号を FFT し、表示する点ごとに 1/6 オクターブの幅でパワーを平均してから、
    +3 dB/oct (1 kHz を 0 dB) の傾きを足す。ピンクノイズはオクターブあたりのエネルギーが一定で、
    FFT のビンごとに見ると -3 dB/oct で下がるので、この傾きで水平になる。
    値は dBFS (0 dBFS のサイン波が 1 kHz で 0 dB) で返す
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

    const std::vector<float>& levels() const noexcept { return smoothedDb; }
    const std::vector<float>& peaks() const noexcept { return peakDb; }

private:
    juce::dsp::FFT fft{fftOrder};
    juce::dsp::WindowingFunction<float> window{static_cast<size_t> (fftSize), juce::dsp::WindowingFunction<float>::hann,
                                               false};
    std::vector<float> fftData = std::vector<float> (2 * fftSize, 0.0f);

    std::vector<float> displayFreqs;
    /** 点ごとの、平均を取るビンの範囲 [lo, hi] と傾き (dB) */
    std::vector<int> binLo, binHi;
    std::vector<float> tiltDb;
    std::vector<double> smoothedPower;
    std::vector<float> smoothedDb, peakDb;
    std::uint32_t lastWritten = 0;
};

} // namespace nagi
