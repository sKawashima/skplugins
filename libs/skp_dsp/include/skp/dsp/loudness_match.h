#pragma once

#include "biquad.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace skp::dsp
{

/**
    ITU-R BS.1770 の K 特性 (聴こえる音量を測るための重み)。高域を持ち上げるシェルフと、低域を切るハイパスの 2 段。
    係数は規格の 48 kHz の値を、どのサンプルレートでも出せる形にしたもの (libebur128 と同じ求め方)
*/
struct KWeighting
{
    BiquadCoefficients shelf, highPass;
    BiquadState shelfState, highPassState;

    void prepare (double sampleRate) noexcept
    {
        {
            const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (std::numbers::pi * f0 / sampleRate);
            const double vh = std::pow (10.0, gainDb / 20.0), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            shelf = {(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                     2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
        }
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773;
            const double k = std::tan (std::numbers::pi * f0 / sampleRate);
            const double a0 = 1.0 + k / q + k * k;
            highPass = {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
        }
        reset();
    }
    void reset() noexcept { shelfState = highPassState = {}; }
    float process (float x) noexcept { return highPassState.process (highPass, shelfState.process (shelf, x)); }
};

/**
    2 つの信号の聴こえる音量 (K 特性の平均パワー) を時定数 timeConstant 秒で追い、後者を前者にそろえる倍率を返す。
    HOMURA Saturator の LINK (Issue #35)。入力が小さくても大きくても、歪ませた後の音量を歪ませる前にそろえる。
    無音に近いと倍率は 1 に戻る (K 特性のパワーに小さな値を足して比べるため)。倍率は ±maxDb に収める
*/
class LoudnessMatch
{
public:
    static constexpr double maxDb = 24.0;

    void prepare (double sampleRate, double timeConstant = 1.0) noexcept
    {
        coefficient = std::exp (-1.0 / (timeConstant * sampleRate));
        referenceWeighting.prepare (sampleRate);
        targetWeighting.prepare (sampleRate);
        reset();
    }
    void reset() noexcept
    {
        referenceWeighting.reset();
        targetWeighting.reset();
        referencePower = targetPower = 0.0;
    }

    /** reference (そろえたい音量の信号) と target (倍率を掛ける信号) を 1 サンプルずつ渡す。target に掛ける倍率を返す */
    float process (float reference, float target) noexcept
    {
        const double r = referenceWeighting.process (reference), t = targetWeighting.process (target);
        referencePower = coefficient * referencePower + (1.0 - coefficient) * r * r;
        targetPower = coefficient * targetPower + (1.0 - coefficient) * t * t;
        const double gain = std::sqrt ((referencePower + floorPower) / (targetPower + floorPower));
        return static_cast<float> (std::clamp (gain, minGain, maxGain));
    }

private:
    static constexpr double floorPower = 1.0e-9; // -90 dB。これより小さい音では倍率が 1 に近づく
    static inline const double maxGain = std::pow (10.0, maxDb / 20.0), minGain = 1.0 / maxGain;

    double coefficient = 0.0;
    KWeighting referenceWeighting, targetWeighting;
    double referencePower = 0.0, targetPower = 0.0;
};

} // namespace skp::dsp
