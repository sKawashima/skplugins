#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace kowane::test
{

inline constexpr double sampleRate = 48000.0;

inline std::vector<float> sine (double hz, double peak, double seconds, double fs = sampleRate)
{
    std::vector<float> v (static_cast<std::size_t> (seconds * fs));
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = static_cast<float> (peak * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / fs));
    return v;
}

/** 区間 [from, to) の RMS を dB で返す */
inline double rmsDb (const std::vector<float>& v, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (auto i = from; i < to; ++i)
        sum += static_cast<double> (v[i]) * v[i];
    const double rms = std::sqrt (sum / static_cast<double> (to - from));
    return 20.0 * std::log10 (rms + 1.0e-20);
}

/** 再現できる一様乱数 (-1..1) */
class Noise
{
public:
    float next() noexcept
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<float> (state >> 8) / static_cast<float> (1u << 23) * 2.0f - 1.0f;
    }

private:
    std::uint32_t state = 12345u;
};

} // namespace kowane::test
