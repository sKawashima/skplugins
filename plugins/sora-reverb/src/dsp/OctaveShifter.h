#pragma once

#include "DelayLine.h"

#include <cmath>
#include <numbers>

namespace sora::dsp
{

/**
    音程を ratio 倍にする (Shimmer は 2 = 1 オクターブ上、Deep は 0.5 = 1 オクターブ下)。
    遅延線を 2 本の読み出し位置で速さを変えて読み、位置が巻き戻る瞬間の継ぎ目を、半周ずらした
    2 つのハン窓の重ね合わせで隠す (窓の和はいつも 1)
*/
class OctaveShifter
{
public:
    void prepare (double sampleRate, float pitchRatio, double windowSeconds = 0.07)
    {
        window = static_cast<float> (sampleRate * windowSeconds);
        line.prepare (static_cast<int> (window) + 8);
        ratio = pitchRatio;
        phase = 0.0f;
    }

    void reset() noexcept
    {
        line.reset();
        phase = 0.0f;
    }

    float process (float x) noexcept
    {
        line.push (x);
        // 読み出しの遅延が 1 サンプルあたり (1 - ratio) ずつ変わると、音程が ratio 倍になる
        phase += (1.0f - ratio) / window;
        phase -= std::floor (phase);
        float other = phase + 0.5f;
        if (other >= 1.0f)
            other -= 1.0f;
        constexpr float twoPi = 2.0f * std::numbers::pi_v<float>;
        const float g1 = 0.5f - 0.5f * std::cos (twoPi * phase);
        const float g2 = 0.5f - 0.5f * std::cos (twoPi * other);
        return g1 * line.read (1.0f + phase * window) + g2 * line.read (1.0f + other * window);
    }

private:
    DelayLine line;
    float window = 1.0f;
    float ratio = 1.0f;
    float phase = 0.0f;
};

} // namespace sora::dsp
