#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace skp::dsp
{

/** 2 次の IIR フィルター (バイクアッド) の係数。a0 で割って正規化してある */
struct BiquadCoefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

/** 転置直接形 II の状態。チャンネルごと・段ごとに 1 つ持つ */
struct BiquadState
{
    double z1 = 0.0, z2 = 0.0;

    float process (const BiquadCoefficients& c, float in) noexcept
    {
        const double x = in;
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return static_cast<float> (y);
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};

/** EQ のバンドの種類。並びは実際に使う周波数の順 (低い方から)。パラメータの値として保存するので、並びを変えない */
enum class BandType
{
    highPass = 0,
    lowShelf = 1,
    bell = 2,
    highShelf = 3,
    lowPass = 4,
};

/** バターワース特性 (山の無い HP / LP) になる 2 次の段の Q */
inline constexpr double butterworthQ = 0.70710678118654752;

/** HP / LP を重ねる段の最大数 (48 dB/oct = 2 次 × 4 段) */
inline constexpr int maxSections = 4;

namespace detail
{
struct Prewarp
{
    double cosW, alpha;
};

inline Prewarp prewarp (double freq, double q, double sampleRate) noexcept
{
    // ナイキストに近づくと係数が不安定になるので、ナイキストの少し下で止める
    const double f = std::clamp (freq, 1.0, sampleRate * 0.49);
    const double w = 2.0 * std::numbers::pi * f / sampleRate;
    return {std::cos (w), std::sin (w) / (2.0 * std::max (q, 1.0e-3))};
}

inline BiquadCoefficients normalise (double b0, double b1, double b2, double a0, double a1, double a2) noexcept
{
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}
} // namespace detail

// 係数の式は RBJ の Audio EQ Cookbook (Robert Bristow-Johnson) による

inline BiquadCoefficients makeBell (double freq, double gainDb, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = detail::prewarp (freq, q, sampleRate);
    const double a = std::pow (10.0, gainDb / 40.0);
    return detail::normalise (1.0 + alpha * a, -2.0 * c, 1.0 - alpha * a, 1.0 + alpha / a, -2.0 * c, 1.0 - alpha / a);
}

inline BiquadCoefficients makeLowShelf (double freq, double gainDb, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = detail::prewarp (freq, q, sampleRate);
    const double a = std::pow (10.0, gainDb / 40.0);
    const double s = 2.0 * std::sqrt (a) * alpha;
    return detail::normalise (a * ((a + 1.0) - (a - 1.0) * c + s), 2.0 * a * ((a - 1.0) - (a + 1.0) * c),
                              a * ((a + 1.0) - (a - 1.0) * c - s), (a + 1.0) + (a - 1.0) * c + s,
                              -2.0 * ((a - 1.0) + (a + 1.0) * c), (a + 1.0) + (a - 1.0) * c - s);
}

inline BiquadCoefficients makeHighShelf (double freq, double gainDb, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = detail::prewarp (freq, q, sampleRate);
    const double a = std::pow (10.0, gainDb / 40.0);
    const double s = 2.0 * std::sqrt (a) * alpha;
    return detail::normalise (a * ((a + 1.0) + (a - 1.0) * c + s), -2.0 * a * ((a - 1.0) + (a + 1.0) * c),
                              a * ((a + 1.0) + (a - 1.0) * c - s), (a + 1.0) - (a - 1.0) * c + s,
                              2.0 * ((a - 1.0) - (a + 1.0) * c), (a + 1.0) - (a - 1.0) * c - s);
}

inline BiquadCoefficients makeHighPass (double freq, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = detail::prewarp (freq, q, sampleRate);
    return detail::normalise ((1.0 + c) / 2.0, -(1.0 + c), (1.0 + c) / 2.0, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
}

inline BiquadCoefficients makeLowPass (double freq, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = detail::prewarp (freq, q, sampleRate);
    return detail::normalise ((1.0 - c) / 2.0, 1.0 - c, (1.0 - c) / 2.0, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
}

/** 係数の、ある周波数での振幅特性 (dB) */
inline double magnitudeDb (const BiquadCoefficients& c, double freq, double sampleRate) noexcept
{
    const double w = 2.0 * std::numbers::pi * freq / sampleRate;
    const double cos1 = std::cos (w), sin1 = std::sin (w);
    const double cos2 = std::cos (2.0 * w), sin2 = std::sin (2.0 * w);
    const double nr = c.b0 + c.b1 * cos1 + c.b2 * cos2;
    const double ni = -(c.b1 * sin1 + c.b2 * sin2);
    const double dr = 1.0 + c.a1 * cos1 + c.a2 * cos2;
    const double di = -(c.a1 * sin1 + c.a2 * sin2);
    const double power = (nr * nr + ni * ni) / std::max (dr * dr + di * di, 1.0e-30);
    return 10.0 * std::log10 (std::max (power, 1.0e-30));
}

/** EQ の 1 バンドの設定 */
struct BandSettings
{
    BandType type = BandType::bell;
    double freq = 1000.0;
    double gainDb = 0.0;
    double q = 0.7;
    /** HP / LP の段の数 (1 段 = 12 dB/oct)。ほかの種類では使わない */
    int sections = 2;
};

/** 1 バンドを、重ねるバイクアッドの段の列にする */
struct BandDesign
{
    std::array<BiquadCoefficients, maxSections> sections{};
    int count = 1;
};

/**
    バンドの設定から、重ねる段の係数を作る。

    HP / LP は、2 次の段を sections 段重ねる。各段の Q はバターワース特性の値にし、
    いちばん Q の大きい段だけに q / butterworthQ を掛ける。q が butterworthQ のとき山の無い特性になり、
    q を上げると切れ目に山 (レゾナンス) ができる
*/
inline BandDesign designBand (const BandSettings& s, double sampleRate) noexcept
{
    BandDesign d;
    switch (s.type)
    {
    case BandType::bell:
        d.sections[0] = makeBell (s.freq, s.gainDb, s.q, sampleRate);
        break;
    case BandType::lowShelf:
        d.sections[0] = makeLowShelf (s.freq, s.gainDb, s.q, sampleRate);
        break;
    case BandType::highShelf:
        d.sections[0] = makeHighShelf (s.freq, s.gainDb, s.q, sampleRate);
        break;
    case BandType::highPass:
    case BandType::lowPass:
    {
        const int n = std::clamp (s.sections, 1, maxSections);
        const int order = 2 * n;
        d.count = n;
        for (int i = 0; i < n; ++i)
        {
            // 2n 次のバターワースを 2 次の段に分けたときの Q。i = n - 1 がいちばん大きい
            double q = 1.0 / (2.0 * std::cos (std::numbers::pi * (2.0 * i + 1.0) / (2.0 * order)));
            if (i == n - 1)
                q *= s.q / butterworthQ;
            d.sections[static_cast<size_t> (n - 1 - i)] = s.type == BandType::highPass
                                                              ? makeHighPass (s.freq, q, sampleRate)
                                                              : makeLowPass (s.freq, q, sampleRate);
        }
        break;
    }
    }
    return d;
}

/** 段の列の、ある周波数での振幅特性 (dB) */
inline double magnitudeDb (const BandDesign& d, double freq, double sampleRate) noexcept
{
    double db = 0.0;
    for (int i = 0; i < d.count; ++i)
        db += magnitudeDb (d.sections[static_cast<size_t> (i)], freq, sampleRate);
    return db;
}

/** Q を、ベルの帯域幅 (オクターブ) にする */
inline double qToOctaves (double q) noexcept
{
    return 2.0 * std::asinh (1.0 / (2.0 * q)) / std::numbers::ln2;
}

/** ベルの帯域幅 (オクターブ) を Q にする */
inline double octavesToQ (double octaves) noexcept
{
    return 1.0 / (2.0 * std::sinh (std::numbers::ln2 * octaves / 2.0));
}

} // namespace skp::dsp
