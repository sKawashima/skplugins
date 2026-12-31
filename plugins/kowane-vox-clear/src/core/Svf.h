#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace kowane::dsp
{

/**
    2 次の状態変数フィルター (TPT 型。Andrew Simper, "Linear Trapezoidal Integrated State Variable Filter")。
    1 回の計算でローパス・バンドパス・ハイパス・オールパスを同時に出す。
    係数を音の途中で変えても発散しにくいので、周波数を動かすハイパスにも使う
*/
class Svf
{
public:
    struct Out
    {
        float lp, bp, hp;
    };

    /** 周波数 g (= tan(pi fc / fs)) と、Q の逆数 k を設定する */
    void setCoefficients (float g, float k) noexcept
    {
        k_ = k;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void set (double cutoffHz, double sampleRate, double q) noexcept
    {
        setCoefficients (prewarp (cutoffHz, sampleRate), static_cast<float> (1.0 / q));
    }

    /** fc をナイキストの手前で止めてから、tan で周波数をゆがめる */
    static float prewarp (double cutoffHz, double sampleRate) noexcept
    {
        const double fc = std::clamp (cutoffHz, 1.0, sampleRate * 0.49);
        return static_cast<float> (std::tan (std::numbers::pi * fc / sampleRate));
    }

    Out process (float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return {v2, v1, x - k_ * v1 - v2};
    }

    float lowpass (float x) noexcept { return process (x).lp; }
    float highpass (float x) noexcept { return process (x).hp; }

    /** オールパス (lp - k bp + hp)。振幅を変えずに位相だけを回す */
    float allpass (float x) noexcept
    {
        const auto o = process (x);
        return x - 2.0f * k_ * o.bp;
    }

    void reset() noexcept { ic1 = ic2 = 0.0f; }

private:
    float k_ = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

} // namespace kowane::dsp
