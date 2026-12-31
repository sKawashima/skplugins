#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace skp::dsp
{

/** ハン窓の等価雑音帯域幅 (ビン単位)。サイン波のパワーは、窓を掛けると近くのビンに合わせてこの倍だけ広がる */
inline constexpr double hannEnbwBins = 1.5;

/**
    FFT のビンごとのパワーから、分数オクターブ帯域のパワーを求めるための表。

    帯域のパワー = (帯域の中のビンあたりのパワーの平均) × (帯域幅 ÷ ビンの幅) ÷ 窓の等価雑音帯域幅。
    帯域幅が周波数に比例するので、ピンクノイズ (ビンあたりのパワーが 1/f) は周波数によらず同じ値になり、
    ビンごとに見たときの -3 dB/oct が +3 dB/oct の傾きで打ち消される。窓の中に収まるサイン波は、振幅 1 のとき 1 (0 dB)
   になる。

    帯域がビン数個分より狭い低域では、平均の代わりに、両隣のビンのパワーを周波数で補間する。
    複数の帯域が同じビンを読んで、値が階段状になるのを防ぐ
*/
class FractionalOctaveBands
{
public:
    /**
        @param centres     帯域の中心周波数 (Hz)
        @param octaves     帯域の幅 (オクターブ)。1/6 オクターブなら 1.0 / 6.0
        @param binWidth    FFT のビンの幅 (Hz) = サンプルレート / FFT の点数
        @param numBins     使えるビンの数 (FFT の点数 / 2)
    */
    FractionalOctaveBands (const std::vector<double>& centres, double octaves, double binWidth, int numBins)
    {
        const double half = std::pow (2.0, octaves / 2.0);
        const int maxBin = std::max (2, numBins - 1);
        maxBinIndex = maxBin;
        bands.reserve (centres.size());
        for (const double f : centres)
        {
            Band b;
            const double loHz = f / half, hiHz = f * half;
            b.scale = (hiHz - loHz) / binWidth / hannEnbwBins;
            b.lo = std::clamp (static_cast<int> (std::ceil (loHz / binWidth)), 1, maxBin);
            b.hi = std::clamp (static_cast<int> (std::floor (hiHz / binWidth)), 1, maxBin);
            b.position = std::clamp (f / binWidth, 1.0, static_cast<double> (maxBin));
            b.interpolate = b.hi - b.lo + 1 < minBinsToAverage;
            bands.push_back (b);
        }
    }

    size_t size() const noexcept { return bands.size(); }

    /** binPower[k] はビン k のパワー (振幅 1 のサイン波が窓の中心のビンに来たとき 1 になるよう正規化したもの) */
    double bandPower (size_t band, const float* binPower) const noexcept
    {
        const auto& b = bands[band];
        double perBin = 0.0;
        if (b.interpolate)
        {
            // k + 1 が使えるビンの範囲を出ないようにする (position は最大で maxBin)
            const int k = std::min (static_cast<int> (std::floor (b.position)), maxBinIndex - 1);
            const double t = std::clamp (b.position - k, 0.0, 1.0);
            perBin = binPower[k] * (1.0 - t) + binPower[k + 1] * t;
        }
        else
        {
            for (int k = b.lo; k <= b.hi; ++k)
                perBin += binPower[k];
            perBin /= (b.hi - b.lo + 1);
        }
        return perBin * b.scale;
    }

private:
    /** 帯域の中のビンがこれより少なければ、平均せずに補間する */
    static constexpr int minBinsToAverage = 3;

    struct Band
    {
        int lo = 1, hi = 1;
        double position = 1.0, scale = 1.0;
        bool interpolate = true;
    };
    std::vector<Band> bands;
    int maxBinIndex = 2;
};

} // namespace skp::dsp
