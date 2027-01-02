#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestSignals.h"
#include "Transformer.h"

using namespace shime;
using namespace shime::dsp;

namespace
{
constexpr double fs = test::sampleRate;

std::vector<float> run (Transformer& t, std::vector<float> x)
{
    for (auto& s : x)
    {
        s = t.process (s, 0);
        t.advance();
    }
    return x;
}

/** 区間の後半 1 秒の、基本波に対する 3 次の倍音の大きさ (dB) */
double thirdHarmonicDb (double hz, double peakDb)
{
    Transformer t;
    t.setEnabled (true);
    t.prepare (fs);
    const auto y = run (t, test::sine (hz, peakDb, 2.0));
    const auto from = static_cast<std::size_t> (fs), to = y.size();
    return 20.0 * std::log10 (test::toneAmplitude (y, from, to, 3.0 * hz) / test::toneAmplitude (y, from, to, hz));
}
} // namespace

TEST_CASE ("トランスは低域ほど 3 次の倍音を足すが、ほとんど歪んで聞こえない程度に薄い")
{
    const double low = thirdHarmonicDb (50.0, -6.0);
    CHECK (low < -50.0);
    CHECK (low > -70.0);
    CHECK (thirdHarmonicDb (1000.0, -6.0) < low - 20.0);
}

TEST_CASE ("トランスは小さい音でも、大きさに対する歪みの割合が残る (ヒステリシス)")
{
    CHECK (thirdHarmonicDb (50.0, -40.0) > thirdHarmonicDb (50.0, -20.0));
}

TEST_CASE ("トランスのオン / オフで、音量はほとんど変わらない")
{
    Transformer t;
    t.setEnabled (true);
    t.prepare (fs);
    for (double level : {-40.0, -18.0, -6.0})
        for (double hz : {50.0, 1000.0})
        {
            const auto x = test::sine (hz, level, 2.0);
            const auto y = run (t, x);
            const auto from = static_cast<std::size_t> (fs);
            INFO (hz << " Hz " << level << " dBFS");
            CHECK (test::rmsDb (y, from, y.size()) - test::rmsDb (x, from, x.size()) == Catch::Approx (0.0).margin (0.1));
        }
}

TEST_CASE ("トランスがオフで切り替えも終わっていれば、音を変えない")
{
    Transformer t;
    t.setEnabled (false);
    t.prepare (fs);
    REQUIRE (t.isSilent());
    const auto x = test::sine (50.0, -6.0, 0.1);
    CHECK (run (t, x) == x);
}

TEST_CASE ("0 dBFS を大きく超える入力でも、足す量は頭打ちになって発散しない")
{
    Transformer t;
    t.prepare (test::sampleRate);
    t.setEnabled (true);
    t.reset();
    double worst = 0.0;
    for (const float x : test::sine (50.0, 30.0, 1.0)) // +30 dBFS (Link で大きく持ち上げたとき)
    {
        const float y = t.process (x, 0);
        t.advance();
        worst = std::max (worst, static_cast<double> (std::abs (y - x)));
    }
    CHECK (worst < 0.2); // 頭打ちのときに足す量は cubic + hysteresis + asymmetry (0.13 ほど)
}
