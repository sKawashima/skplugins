#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "GainCurve.h"

using namespace shime::dsp;

TEST_CASE ("2A の閾値は、CLA-2A の Peak Reduction と同じ目盛りで、上げるほど下がる")
{
    // 測った点 (CurveData.h) をそのまま通る
    CHECK (threshold2A (60.0f) == Catch::Approx (data::threshold2A[12]));
    CHECK (threshold2A (40.0f) > 0.0f); // 40 以下では 0 dBFS の正弦波でもほぼかからない
    float prev = threshold2A (0.0f);
    for (float r = 1.0f; r <= 100.0f; r += 1.0f)
    {
        INFO ("Reduction " << r);
        CHECK (threshold2A (r) < prev);
        prev = threshold2A (r);
    }
}

TEST_CASE ("表は閾値で 3 dB 沈み、閾値より十分下では沈めない")
{
    for (int m = 0; m < numModes; ++m)
    {
        const auto c = curveFor (static_cast<Mode> (m));
        INFO ("mode " << m);
        CHECK (c.reductionDb (0.0f) == Catch::Approx (3.0f).margin (0.35f));
        CHECK (c.reductionDb (-14.0f) == 0.0f);
        CHECK (c.overForReduction (c.reductionDb (10.0f)) == Catch::Approx (10.0f).margin (0.01f));
    }
}

TEST_CASE ("どのモードでも、同じ Reduction で 0 VU の正弦波を同じだけ沈める")
{
    for (float r : {55.0f, 70.0f, 85.0f, 100.0f})
    {
        const float target = referenceReductionDb (Mode::twoA, r);
        REQUIRE (target > 3.0f);
        for (int m = 1; m < numModes; ++m)
        {
            INFO ("Reduction " << r << " mode " << m);
            CHECK (referenceReductionDb (static_cast<Mode> (m), r) == Catch::Approx (target).margin (0.05f));
        }
    }
}

TEST_CASE ("0 VU で 3 dB 未満しか沈めない Reduction では、どのモードも閾値を 2A にそろえる")
{
    for (float r : {0.0f, 30.0f, 45.0f})
    {
        REQUIRE (threshold2A (r) >= referenceLevelDb);
        for (int m = 1; m < numModes; ++m)
            CHECK (thresholdFor (static_cast<Mode> (m), r) == threshold2A (r));
    }
}

TEST_CASE ("どの表も、入力を上げると出力が下がらない (フィードバック型の表を作れる)")
{
    // 1 dB あたりの沈み量の増え方が 1 未満 (GainCurve::feedbackForm の二分法の前提)
    for (int m = 0; m < numModes; ++m)
    {
        const auto c = curveFor (static_cast<Mode> (m));
        for (int i = 0; i + 1 < data::curvePoints; ++i)
        {
            const float d = data::curveFirstDb + static_cast<float> (i);
            INFO ("mode " << m << " distance " << d);
            CHECK (c.reductionDb (d + 1.0f) - c.reductionDb (d) < 1.0f);
        }
    }
}
