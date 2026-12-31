#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <skp/dsp/decibels.h>

using Catch::Approx;

TEST_CASE ("dbToGain は 0 dB で 1、-6.02 dB でほぼ半分になる")
{
    CHECK (skp::dsp::dbToGain (0.0f) == Approx (1.0f));
    CHECK (skp::dsp::dbToGain (-6.0206f) == Approx (0.5f).epsilon (0.001));
    CHECK (skp::dsp::dbToGain (20.0f) == Approx (10.0f));
}

TEST_CASE ("dbToGain は minusInfinityDb 以下を無音にする")
{
    CHECK (skp::dsp::dbToGain (skp::dsp::minusInfinityDb) == 0.0f);
    CHECK (skp::dsp::dbToGain (-200.0f) == 0.0f);
}

TEST_CASE ("gainToDb は dbToGain の逆で、0 以下は minusInfinityDb になる")
{
    CHECK (skp::dsp::gainToDb (skp::dsp::dbToGain (-12.0f)) == Approx (-12.0f));
    CHECK (skp::dsp::gainToDb (0.0f) == skp::dsp::minusInfinityDb);
    CHECK (skp::dsp::gainToDb (-1.0f) == skp::dsp::minusInfinityDb);
}
