#pragma once

#include <cmath>
#include <numbers>

namespace skp::dsp
{

/**
    直流を取り除く 1 次のハイパス (y[n] = x[n] - x[n-1] + r * y[n-1])。
    非対称に歪ませると直流が出るので、その後に置く。cutoffHz より十分上の音はほぼそのまま通る
*/
class DcBlocker
{
public:
    void prepare (double sampleRate, double cutoffHz = 5.0) noexcept
    {
        r = std::exp (-2.0 * std::numbers::pi * cutoffHz / sampleRate);
        reset();
    }

    void reset() noexcept { x1 = y1 = 0.0; }

    float process (float x) noexcept
    {
        const double y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return static_cast<float> (y);
    }

private:
    double r = 0.0, x1 = 0.0, y1 = 0.0;
};

} // namespace skp::dsp
