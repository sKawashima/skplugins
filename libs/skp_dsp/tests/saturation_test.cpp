#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <skp/dsp/saturation.h>

#include <cmath>

using Catch::Approx;
namespace sat = skp::dsp::saturation;

TEST_CASE ("曲線は原点を通り、原点での傾きは Analog・Tube・中間のどれでも 1")
{
    for (const double c : {0.0, 0.5, 1.0})
    {
        CHECK (sat::shape (0.0, c) == Approx (0.0).margin (1e-12));
        const double h = 1e-6;
        CHECK ((sat::shape (h, c) - sat::shape (-h, c)) / (2 * h) == Approx (1.0).epsilon (1e-6));
    }
}

TEST_CASE ("小さい音はほぼそのまま通る (-40 dBFS で 0.1% 以内)")
{
    for (const double c : {0.0, 0.5, 1.0})
        CHECK (sat::shape (0.01, c) == Approx (0.01).epsilon (0.001));
}

TEST_CASE ("Analog は対称、Tube は正の側が 1 で頭打ちになり、負の側はゆっくり伸びる非対称")
{
    CHECK (sat::analog (0.8) == Approx (-sat::analog (-0.8)));
    CHECK (sat::tube (3.0) < 1.0);
    CHECK (sat::tube (-3.0) < -1.5);
    CHECK (std::abs (sat::tube (2.0)) < std::abs (sat::tube (-2.0)));
}

TEST_CASE ("Drive 0 dB では、-12 dBFS の音でも倍音は -40 dB より小さい (ほぼ原音)")
{
    for (const double c : {0.0, 0.5, 1.0})
    {
        const auto h = sat::harmonicsDb (0.25, 1.0, c);
        for (int k = 1; k < sat::maxHarmonic; ++k)
            CHECK (h[static_cast<std::size_t> (k)] < -40.0);
    }
}

TEST_CASE ("Analog は奇数倍音だけ、Tube は偶数倍音も出る")
{
    const double drive = std::pow (10.0, 12.0 / 20.0);
    const auto a = sat::harmonicsDb (0.5, drive, 0.0);
    CHECK (a[0] == Approx (0.0));
    CHECK (a[1] < -100.0); // 2 倍
    CHECK (a[2] > -40.0);  // 3 倍
    CHECK (a[3] < -100.0); // 4 倍

    const auto t = sat::harmonicsDb (0.5, drive, 1.0);
    CHECK (t[1] > -40.0); // 2 倍
    CHECK (t[1] > a[1] + 60.0);
}

TEST_CASE ("倍音は Drive を上げるほど大きくなる")
{
    const auto low = sat::harmonicsDb (0.25, 1.0, 0.5);
    const auto mid = sat::harmonicsDb (0.25, std::pow (10.0, 12.0 / 20.0), 0.5);
    CHECK (mid[1] > low[1] + 10.0);
    CHECK (mid[2] > low[2] + 10.0);
}

TEST_CASE ("LINK のゲインは、Drive 0 dB ではほぼ 1、Drive を上げると基準の音の実効値をそろえる")
{
    CHECK (sat::linkGain (1.0, 0.5) == Approx (1.0).epsilon (0.02));

    for (const double db : {6.0, 12.0, 24.0})
    {
        for (const double c : {0.0, 0.5, 1.0})
        {
            const double drive = std::pow (10.0, db / 20.0);
            const double g = sat::linkGain (drive, c);
            CHECK (g < 1.0);

            // 基準のサイン波 (-18 dBFS rms) を通した結果の実効値 (直流を除く) が、元と同じになる
            const double amp = std::pow (10.0, -18.0 / 20.0) * std::sqrt (2.0);
            const int n = 4096;
            double mean = 0.0, power = 0.0;
            for (int i = 0; i < n; ++i)
                mean += sat::shape (drive * amp * std::sin (2.0 * 3.14159265358979 * i / n), c);
            mean /= n;
            for (int i = 0; i < n; ++i)
            {
                const double y = g * (sat::shape (drive * amp * std::sin (2.0 * 3.14159265358979 * i / n), c) - mean);
                power += y * y;
            }
            CHECK (std::sqrt (power / n) == Approx (amp / std::sqrt (2.0)).epsilon (0.01));
        }
    }
}

TEST_CASE ("SAT は、つぶれていなければ 0 dB、Drive を上げるほど大きくなる")
{
    CHECK (sat::squashDb (0.0, 4.0, 0.5) == 0.0);
    CHECK (sat::squashDb (0.001, 1.0, 0.5) == Approx (0.0).margin (0.01));
    const double s6 = sat::squashDb (0.5, std::pow (10.0, 6.0 / 20.0), 0.5);
    const double s24 = sat::squashDb (0.5, std::pow (10.0, 24.0 / 20.0), 0.5);
    CHECK (s6 > 1.0);
    CHECK (s24 > s6 + 6.0);
}
