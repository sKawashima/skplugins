#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <skp/dsp/dc_blocker.h>

#include <cmath>

using Catch::Approx;

TEST_CASE ("DcBlocker は直流を 0 に近づける")
{
    skp::dsp::DcBlocker dc;
    dc.prepare (48000.0);
    float y = 1.0f;
    for (int i = 0; i < 48000; ++i)
        y = dc.process (0.5f);
    CHECK (std::abs (y) < 1.0e-3f);
}

TEST_CASE ("DcBlocker は 50 Hz 以上のサイン波をほぼそのまま通す (振幅の差 1% 以内)")
{
    for (const double hz : {50.0, 1000.0})
    {
        skp::dsp::DcBlocker dc;
        dc.prepare (48000.0);
        float peak = 0.0f;
        for (int i = 0; i < 96000; ++i)
        {
            const float y = dc.process (static_cast<float> (std::sin (2.0 * 3.14159265358979 * hz * i / 48000.0)));
            if (i > 48000)
                peak = std::fmax (peak, std::abs (y));
        }
        CHECK (peak == Approx (1.0f).epsilon (0.01));
    }
}
