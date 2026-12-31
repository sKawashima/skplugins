#include <skp/dsp/band_power.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace skp::dsp;
using Catch::Approx;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int fftSize = 8192;
constexpr int numBins = fftSize / 2;
constexpr double binWidth = sampleRate / fftSize;

double toDb (double p)
{
    return 10.0 * std::log10 (p);
}

/** 10 Hz〜20 kHz を 1/48 オクターブおきに並べた中心周波数 */
std::vector<double> displayCentres()
{
    std::vector<double> f;
    for (double v = 10.0; v <= 20000.0; v *= std::pow (2.0, 1.0 / 48.0))
        f.push_back (v);
    return f;
}
} // namespace

TEST_CASE ("ピンクノイズ (ビンあたりのパワーが 1/f) は、どの帯域でもほぼ同じパワーになる")
{
    std::vector<float> binPower (numBins + 1, 0.0f);
    for (int k = 1; k <= numBins; ++k)
        binPower[static_cast<size_t> (k)] = static_cast<float> (1.0 / (k * binWidth));

    const auto centres = displayCentres();
    const FractionalOctaveBands bands (centres, 1.0 / 6.0, binWidth, numBins);

    std::vector<double> ref{1000.0};
    const FractionalOctaveBands refBand (ref, 1.0 / 6.0, binWidth, numBins);
    const double refDb = toDb (refBand.bandPower (0, binPower.data()));

    double maxDev = 0.0;
    double prevDb = 0.0;
    double maxStep = 0.0;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const double db = toDb (bands.bandPower (i, binPower.data()));
        maxDev = std::max (maxDev, std::abs (db - refDb));
        if (i > 0)
            maxStep = std::max (maxStep, std::abs (db - prevDb));
        prevDb = db;
    }
    // 低域の補間は 1/f の曲がりの分だけ少し高く出る (最大 0.5 dB ほど)
    CHECK (maxDev < 0.6);
    // 隣り合う点で値が階段状に跳ばない
    CHECK (maxStep < 0.2);
}

TEST_CASE ("帯域に収まる 0 dBFS のサイン波は 0 dB になる")
{
    // ハン窓では、ビンの中心にあるサイン波のパワーが、そのビンに 1、両隣に 1/4 ずつ出る
    std::vector<float> binPower (numBins + 1, 0.0f);
    const int k0 = 171; // 約 1 kHz
    binPower[k0] = 1.0f;
    binPower[k0 - 1] = binPower[k0 + 1] = 0.25f;

    const std::vector<double> centres{k0 * binWidth};
    const FractionalOctaveBands bands (centres, 1.0 / 6.0, binWidth, numBins);
    CHECK (toDb (bands.bandPower (0, binPower.data())) == Approx (0.0).margin (0.3));
}

TEST_CASE ("ナイキストに近い帯域でも、使えるビンの外を読まない")
{
    std::vector<float> binPower (numBins + 1, 1.0f);
    binPower[numBins] = std::nanf ("");
    const std::vector<double> centres{20000.0, 23990.0, 30000.0};
    const FractionalOctaveBands bands (centres, 1.0 / 6.0, binWidth, numBins);
    for (size_t i = 0; i < bands.size(); ++i)
        CHECK (std::isfinite (bands.bandPower (i, binPower.data())));
}
