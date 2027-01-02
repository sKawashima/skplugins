#pragma once

#include <skp/dsp/biquad.h>

#include <algorithm>
#include <cmath>
#include <numbers>

/**
    バンドのソロ (選んだバンドの帯域だけを聞く) で、EQ に入ってきた音から抜き出す帯域の設計。Issue #41。

    抜き出すのは、そのバンドが効いている側:
    - ベル: その周波数・Q のバンドパス (中心で 0 dB)
    - HP: 周波数より下 (削られる側)。同じ段の数のローパス
    - LP: 周波数より上。同じ段の数のハイパス
    - Low Shelf: 周波数より下 (12 dB/oct のローパス) / High Shelf: 周波数より上 (12 dB/oct のハイパス)

    ベルとシェルフにはバンドのゲインを掛け、HP / LP は元の大きさで聞く。
    JUCE に依存しないので、JUCE 抜きで単体テストする
*/
namespace nagi::core
{

/** ソロで掛ける段の列と、掛ける大きさ (リニア) */
struct SoloDesign
{
    skp::dsp::BandDesign filter;
    double gain = 1.0;
};

/** 中心の周波数で 0 dB になるバンドパス (RBJ の Audio EQ Cookbook の "constant 0 dB peak gain") */
inline skp::dsp::BiquadCoefficients makeBandPass (double freq, double q, double sampleRate) noexcept
{
    const auto [c, alpha] = skp::dsp::detail::prewarp (freq, q, sampleRate);
    return skp::dsp::detail::normalise (alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
}

inline SoloDesign designSolo (const skp::dsp::BandSettings& s, double sampleRate) noexcept
{
    using skp::dsp::BandType;
    SoloDesign d;
    const double bandGain = std::pow (10.0, s.gainDb / 20.0);
    switch (s.type)
    {
    case BandType::bell:
        d.filter.sections[0] = makeBandPass (s.freq, s.q, sampleRate);
        d.gain = bandGain;
        break;
    case BandType::lowShelf:
        d.filter.sections[0] = skp::dsp::makeLowPass (s.freq, skp::dsp::butterworthQ, sampleRate);
        d.gain = bandGain;
        break;
    case BandType::highShelf:
        d.filter.sections[0] = skp::dsp::makeHighPass (s.freq, skp::dsp::butterworthQ, sampleRate);
        d.gain = bandGain;
        break;
    case BandType::highPass:
    case BandType::lowPass:
    {
        // 削られる側を、山 (レゾナンス) の無いバターワースで抜く
        skp::dsp::BandSettings side = s;
        side.type = s.type == BandType::highPass ? BandType::lowPass : BandType::highPass;
        side.q = skp::dsp::butterworthQ;
        d.filter = skp::dsp::designBand (side, sampleRate);
        d.gain = 1.0;
        break;
    }
    }
    return d;
}

/** ソロの段の列と大きさを合わせた、ある周波数での振幅特性 (dB) */
inline double soloMagnitudeDb (const SoloDesign& d, double freq, double sampleRate) noexcept
{
    return skp::dsp::magnitudeDb (d.filter, freq, sampleRate) + 20.0 * std::log10 (std::max (d.gain, 1.0e-30));
}

/** ソロで聞く帯域 (Hz)。画面で、この外を暗くする */
struct SoloRange
{
    double low, high;
};

/**
    ソロで聞く帯域。ベルはバンドパスの -3 dB の点の間、HP・Low Shelf は周波数より下、
    LP・High Shelf は周波数より上 (lowest / highest は表示の端)
*/
inline SoloRange soloRange (const skp::dsp::BandSettings& s, double lowest, double highest) noexcept
{
    using skp::dsp::BandType;
    switch (s.type)
    {
    case BandType::bell:
    {
        // 2 次のバンドパスの -3 dB の点は f0 (√(1 + 1/(4Q²)) ∓ 1/(2Q))
        const double q = std::max (s.q, 1.0e-3);
        const double root = std::sqrt (1.0 + 1.0 / (4.0 * q * q));
        return {s.freq * (root - 1.0 / (2.0 * q)), s.freq * (root + 1.0 / (2.0 * q))};
    }
    case BandType::highPass:
    case BandType::lowShelf:
        return {lowest, s.freq};
    case BandType::lowPass:
    case BandType::highShelf:
        return {s.freq, highest};
    }
    return {lowest, highest};
}

/** 段の組み方 (段の数・係数の形) が変わるか。変わるときはクロスフェードでつなぐ */
inline bool soloStructureDiffers (const skp::dsp::BandSettings& a, const skp::dsp::BandSettings& b) noexcept
{
    using skp::dsp::BandType;
    const bool pass = a.type == BandType::highPass || a.type == BandType::lowPass;
    return a.type != b.type || (pass && a.sections != b.sections);
}

} // namespace nagi::core
