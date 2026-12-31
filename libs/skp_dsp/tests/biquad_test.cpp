#include <skp/dsp/biquad.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace skp::dsp;
using Catch::Approx;

namespace
{
constexpr double sr = 48000.0;

double bandDb (BandType type, double freq, double gain, double q, int sections, double at)
{
    return magnitudeDb (designBand ({type, freq, gain, q, sections}, sr), at, sr);
}
} // namespace

TEST_CASE ("ベルは中心の周波数でゲインどおりになり、遠い周波数では 0 dB に戻る")
{
    CHECK (bandDb (BandType::bell, 1000.0, 6.0, 0.7, 1, 1000.0) == Approx (6.0).margin (1.0e-6));
    CHECK (bandDb (BandType::bell, 1000.0, -12.0, 2.0, 1, 1000.0) == Approx (-12.0).margin (1.0e-6));
    CHECK (std::abs (bandDb (BandType::bell, 1000.0, 6.0, 2.0, 1, 20.0)) < 0.05);
}

TEST_CASE ("ゲイン 0 dB のベルとシェルフは、どの周波数でも 0 dB")
{
    for (double f : {20.0, 100.0, 1000.0, 10000.0})
    {
        CHECK (bandDb (BandType::bell, 500.0, 0.0, 0.7, 1, f) == Approx (0.0).margin (1.0e-9));
        CHECK (bandDb (BandType::lowShelf, 500.0, 0.0, 0.7, 1, f) == Approx (0.0).margin (1.0e-9));
        CHECK (bandDb (BandType::highShelf, 500.0, 0.0, 0.7, 1, f) == Approx (0.0).margin (1.0e-9));
    }
}

TEST_CASE ("ローシェルフは低域でゲインどおり、高域で 0 dB。ハイシェルフはその逆")
{
    CHECK (bandDb (BandType::lowShelf, 500.0, 9.0, 0.7, 1, 20.0) == Approx (9.0).margin (0.05));
    CHECK (std::abs (bandDb (BandType::lowShelf, 500.0, 9.0, 0.7, 1, 15000.0)) < 0.05);
    CHECK (bandDb (BandType::highShelf, 2000.0, -6.0, 0.7, 1, 18000.0) == Approx (-6.0).margin (0.1));
    CHECK (std::abs (bandDb (BandType::highShelf, 2000.0, -6.0, 0.7, 1, 30.0)) < 0.05);
}

TEST_CASE ("バターワースの HP / LP は、段の数によらず切れ目の周波数で -3 dB")
{
    for (int n = 1; n <= maxSections; ++n)
    {
        CHECK (bandDb (BandType::highPass, 100.0, 0.0, butterworthQ, n, 100.0) == Approx (-3.0103).margin (0.01));
        CHECK (bandDb (BandType::lowPass, 5000.0, 0.0, butterworthQ, n, 5000.0) == Approx (-3.0103).margin (0.02));
    }
}

TEST_CASE ("HP の傾きは 1 段あたり 12 dB/oct")
{
    for (int n = 1; n <= maxSections; ++n)
    {
        // 切れ目より十分低い所で、1 オクターブ下がると 12n dB 下がる
        const double a = bandDb (BandType::highPass, 1000.0, 0.0, butterworthQ, n, 50.0);
        const double b = bandDb (BandType::highPass, 1000.0, 0.0, butterworthQ, n, 25.0);
        CHECK (a - b == Approx (12.0 * n).margin (0.2));
    }
}

TEST_CASE ("HP / LP の Q を上げると、切れ目に山ができる")
{
    CHECK (bandDb (BandType::highPass, 100.0, 0.0, 4.0, 2, 100.0) > 3.0);
    CHECK (bandDb (BandType::lowPass, 5000.0, 0.0, 4.0, 1, 5000.0) > 3.0);
}

TEST_CASE ("ナイキストを超える周波数を渡しても、係数が有限の値になる")
{
    const auto d = designBand ({BandType::bell, 30000.0, 12.0, 40.0, 1}, 44100.0);
    CHECK (std::isfinite (d.sections[0].b0));
    CHECK (std::isfinite (magnitudeDb (d, 1000.0, 44100.0)));
}

TEST_CASE ("Q とオクターブ幅は互いに戻せる。Q 0.7 は約 1.9 オクターブ")
{
    CHECK (qToOctaves (0.7) == Approx (1.917).margin (0.001));
    CHECK (octavesToQ (qToOctaves (3.3)) == Approx (3.3));
}

TEST_CASE ("処理した信号の振幅は、振幅特性の計算と一致する")
{
    const auto c = makeBell (1000.0, 6.0, 1.0, sr);
    BiquadState st;
    double peak = 0.0;
    for (int i = 0; i < 48000; ++i)
    {
        const auto x = static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / sr));
        const float y = st.process (c, x);
        if (i > 24000)
            peak = std::max (peak, static_cast<double> (std::abs (y)));
    }
    CHECK (20.0 * std::log10 (peak) == Approx (6.0).margin (0.05));
}
