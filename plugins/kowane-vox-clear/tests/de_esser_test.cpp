#include <catch2/catch_test_macros.hpp>

#include "DeEsser.h"
#include "TestSignals.h"

#include <numbers>

using namespace kowane;

namespace
{
constexpr double fs = test::sampleRate;

/** 母音のような音: 200 Hz の倍音を 3 kHz まで (高いほど弱く) */
std::vector<float> vowel (double peak, double seconds)
{
    std::vector<float> v (static_cast<std::size_t> (seconds * fs));
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        double s = 0.0;
        for (int h = 1; h * 200 <= 3000; ++h)
            s += std::sin (2.0 * std::numbers::pi * 200.0 * h * static_cast<double> (i) / fs + h) / h;
        v[i] = static_cast<float> (peak * s * 0.4);
    }
    return v;
}

/** サ行のような音: from–to Hz に 50 Hz おきに並べた正弦波 (位相はばらばら) */
std::vector<float> sibilance (double fromHz, double toHz, double peak, double seconds)
{
    std::vector<float> v (static_cast<std::size_t> (seconds * fs));
    int n = 0;
    for (double f = fromHz; f <= toHz; f += 50.0)
        ++n;
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        double s = 0.0;
        int k = 0;
        for (double f = fromHz; f <= toHz; f += 50.0, ++k)
            s += std::sin (2.0 * std::numbers::pi * f * static_cast<double> (i) / fs + k * 2.39996);
        v[i] = static_cast<float> (peak * s / std::sqrt (n * 0.5));
    }
    return v;
}

std::vector<float> mix (const std::vector<float>& a, const std::vector<float>& b)
{
    auto v = a;
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] += b[i];
    return v;
}

struct Result
{
    std::vector<float> out;
    std::array<double, dsp::DeEsser::numBands> meanReductionDb{};
};

Result run (const std::vector<float>& x, float amount)
{
    dsp::DeEsser d;
    d.prepare (fs);
    d.setAmount (amount);
    Result r;
    r.out = x;
    const auto from = x.size() / 2;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        d.process (&r.out[i], 1);
        if (i >= from)
            for (int b = 0; b < dsp::DeEsser::numBands; ++b)
                r.meanReductionDb[static_cast<std::size_t> (b)] += d.reductionsDb()[static_cast<std::size_t> (b)];
    }
    for (auto& m : r.meanReductionDb)
        m /= static_cast<double> (x.size() - from);
    return r;
}
} // namespace

TEST_CASE ("De-esser は Amount 0 では振幅を変えない (分けて足し戻すと平らに戻る)")
{
    for (double hz : {200.0, 1000.0, 4000.0, 5000.0, 7000.0, 10000.0, 12000.0, 16000.0})
    {
        const auto x = test::sine (hz, 0.5, 1.0);
        const auto r = run (x, 0.0f);
        const auto from = x.size() / 2;
        INFO (hz << " Hz");
        CHECK (std::abs (test::rmsDb (r.out, from, x.size()) - test::rmsDb (x, from, x.size())) < 0.02);
    }
}

TEST_CASE ("De-esser はサ行の無い声では、Amount 100% でも下げない")
{
    const auto x = vowel (0.5, 1.0);
    const auto r = run (x, 1.0f);
    for (auto m : r.meanReductionDb)
        CHECK (m < 0.05);
    const auto from = x.size() / 2;
    CHECK (std::abs (test::rmsDb (r.out, from, x.size()) - test::rmsDb (x, from, x.size())) < 0.05);
}

TEST_CASE ("De-esser は初期の Amount 30% で、強いサ行を 2–3 dB 下げる")
{
    const auto x = mix (sibilance (6200.0, 8200.0, 0.5, 1.0), vowel (0.12, 1.0));
    const auto r = run (x, 0.3f);
    CHECK (r.meanReductionDb[1] > 2.0);
    CHECK (r.meanReductionDb[1] < 3.0);
}

TEST_CASE ("De-esser は Amount 100% でも 6 dB より下げない")
{
    const auto x = sibilance (6200.0, 8200.0, 0.5, 1.0);
    const auto r = run (x, 1.0f);
    for (auto m : r.meanReductionDb)
        CHECK (m <= dsp::DeEsser::maxReductionDb + 1.0e-4);
    CHECK (r.meanReductionDb[1] > 5.5);
}

TEST_CASE ("De-esser はサ行のある帯域だけを下げる")
{
    const auto x = mix (sibilance (6200.0, 8200.0, 0.5, 1.0), vowel (0.12, 1.0));
    const auto r = run (x, 0.3f);
    CHECK (r.meanReductionDb[1] > r.meanReductionDb[0] + 1.0);
    CHECK (r.meanReductionDb[1] > r.meanReductionDb[2] + 1.0);
}
