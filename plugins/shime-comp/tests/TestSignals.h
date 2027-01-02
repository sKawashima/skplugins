#pragma once

#include <cmath>
#include <numbers>
#include <vector>

namespace shime::test
{

/** テストは 2 倍のオーバーサンプリングのあとと同じ 96 kHz で回す */
inline constexpr double sampleRate = 96000.0;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

/** ピークが peakDb (dBFS) の正弦波 */
inline std::vector<float> sine (double hz, double peakDb, double seconds, double fs = sampleRate)
{
    std::vector<float> v (static_cast<std::size_t> (seconds * fs));
    const double a = dbToGain (peakDb);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = static_cast<float> (a * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / fs));
    return v;
}

/** 区間 [from, to) の RMS (dB) */
inline double rmsDb (const std::vector<float>& v, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (auto i = from; i < to; ++i)
        sum += static_cast<double> (v[i]) * v[i];
    return 10.0 * std::log10 (sum / static_cast<double> (to - from) + 1.0e-30);
}

/** 区間 [from, to) の、周波数 hz の成分の振幅 (ハン窓をかけた DFT の 1 点) */
inline double toneAmplitude (const std::vector<float>& v, std::size_t from, std::size_t to, double hz, double fs = sampleRate)
{
    double re = 0.0, im = 0.0, wsum = 0.0;
    const double n = static_cast<double> (to - from);
    for (auto i = from; i < to; ++i)
    {
        const double k = static_cast<double> (i - from);
        const double w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * k / n);
        const double ph = 2.0 * std::numbers::pi * hz * static_cast<double> (i) / fs;
        re += w * v[i] * std::cos (ph);
        im += w * v[i] * std::sin (ph);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

} // namespace shime::test
