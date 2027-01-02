#pragma once

#include "DelayLine.h"
#include "OctaveShifter.h"

#include <array>
#include <cmath>

namespace sora::dsp
{

/**
    性格 (Close / Wide / Drift) ごとの、残響の部屋の作り。
    遅延線の長さ (Size が 1 倍のとき) は互いに割り切れない値にして、響きが特定の音程にたまらないようにする
*/
struct CharacterDesign
{
    std::array<float, 8> lineMs;
    float modRateHz;           // 揺れ (Motion) の速さ。性格ごとに固定 (Issue #48)
    bool loopAllpass;          // ループの中にオールパスを入れて、くり返すたびに音をぼかす (Drift)
    std::array<float, 8> apMs; // ループの中のオールパスの長さ
};

inline constexpr std::array<CharacterDesign, 3> characterDesigns{{
    // Close: 短い線で、密度がすぐ上がる近い響き
    {{11.3f, 13.7f, 17.1f, 19.9f, 23.3f, 27.1f, 29.9f, 33.7f}, 0.9f, false, {}},
    // Wide: 長めの線で、広く滑らかな響き
    {{29.1f, 37.3f, 43.9f, 53.1f, 61.7f, 71.3f, 79.9f, 89.1f}, 0.5f, false, {}},
    // Drift: さらに長い線に、ループの中のオールパスと遅い揺れ。輪郭がぼやけて漂う響き
    {{41.3f, 53.9f, 67.1f, 79.3f, 97.7f, 113.1f, 131.3f, 149.9f},
     0.23f,
     true,
     {5.3f, 7.9f, 6.1f, 9.7f, 4.7f, 8.3f, 11.1f, 6.7f}},
}};

/** Size 0〜100 % を、遅延線の長さの倍率にする */
inline constexpr float minSizeScale = 0.35f, maxSizeScale = 1.65f;
inline float sizeScaleFor (float size01) noexcept { return minSizeScale + (maxSizeScale - minSizeScale) * size01; }

/** Motion が 100 % のときの、遅延線の長さの揺れ幅 (秒) */
inline constexpr float maxModSeconds = 0.0085f;

/**
    8 本の遅延線のフィードバック・ディレイ・ネットワーク (FDN)。遅延線の出力をアダマール行列で混ぜて戻す。
    行列はエネルギーを保つので、ループの減衰は遅延線ごとの倍率 (Decay から決める) と Darkness のローパスだけで決まる。
    Freeze では倍率を 1 にし、ローパスを外し、入力を止める (RAUM の Freeze と同じく、残響をそのまま鳴らし続ける)
*/
class Fdn
{
public:
    static constexpr int numLines = 8;

    struct Settings
    {
        float sizeScale = 1.0f;
        float t60 = 2.0f;           // 秒 (-60 dB まで下がる時間)
        float darkness = 0.35f;     // 0〜1
        float motion = 0.2f;        // 0〜1
        float shimmer = 0.0f;       // 0〜1
        float loopDiffusion = 0.7f; // 0〜1 (Drift のループの中のオールパス)
        bool freeze = false;
    };

    void prepare (double sr)
    {
        sampleRate = sr;
        inputSlew = static_cast<float> (1.0 - std::exp (-1.0 / (0.01 * sr)));
        modSlew = static_cast<float> (1.0 - std::exp (-1.0 / (0.1 * sr)));
        const int maxLine = static_cast<int> (sr * (0.150 * maxSizeScale + maxModSeconds)) + 8;
        for (auto& l : lines)
            l.prepare (maxLine);
        for (auto& a : loopAllpasses)
            a.prepare (static_cast<int> (sr * 0.012 * maxSizeScale) + 4);
        shimmerShifter.prepare (sr, 2.0f);
        setCharacter (1);
        reset();
    }

    void reset() noexcept
    {
        for (auto& l : lines)
            l.reset();
        for (auto& a : loopAllpasses)
            a.reset();
        shimmerShifter.reset();
        lowpass.fill (0.0f);
        for (int i = 0; i < numLines; ++i)
        {
            // 揺れの位相を線ごとにずらす
            const float ph = 2.0f * 3.14159265f * static_cast<float> (i) / numLines;
            lfoCos[static_cast<size_t> (i)] = std::cos (ph);
            lfoSin[static_cast<size_t> (i)] = std::sin (ph);
        }
        inputGain = settings.freeze ? 0.0f : 1.0f;
        snapNext = true;
    }

    void setCharacter (int c) noexcept
    {
        design = &characterDesigns[static_cast<size_t> (c < 0 ? 0 : (c > 2 ? 2 : c))];
        for (int i = 0; i < numLines; ++i)
        {
            // 線ごとに少しずつ速さを変え、揺れがそろって聞こえないようにする
            const double rate = design->modRateHz * (0.75 + 0.07 * i);
            const double w = 2.0 * 3.14159265358979 * rate / sampleRate;
            rotCos[static_cast<size_t> (i)] = static_cast<float> (std::cos (w));
            rotSin[static_cast<size_t> (i)] = static_cast<float> (std::sin (w));
        }
    }

    /** 線の長さを、次の update で目標へすぐ合わせる (性格を変えたとき。なめらかに動かすと音程が大きく動く) */
    void snapLengths() noexcept { snapNext = true; }

    /**
        区切りごとに呼ぶ。倍率・ローパス・揺れ幅を今の設定から計算する。
        線の長さは、区切りの numSamples のあいだに 1 サンプルずつ目標へ移す (区切りごとに跳ぶとジッパー状に鳴る)
    */
    void update (const Settings& s, int numSamples) noexcept
    {
        settings = s;
        const float t60 = s.t60 < 0.05f ? 0.05f : s.t60;
        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            // Freeze のときだけ整数のサンプルに丸める。小数だと線形補間がループを回るたびに高い音を削り、響きが痩せる
            float target = design->lineMs[k] * 0.001f * s.sizeScale * static_cast<float> (sampleRate);
            if (s.freeze)
                target = std::round (target);
            lineTarget[k] = target;
            if (snapNext)
                lineSamples[k] = target;
            lineStep[k] = (target - lineSamples[k]) / static_cast<float> (numSamples > 0 ? numSamples : 1);
            const float seconds = target / static_cast<float> (sampleRate);
            gain[k] = s.freeze ? 1.0f : std::pow (10.0f, -3.0f * seconds / t60);
            if (design->loopAllpass)
                loopAllpasses[k].setDelay (static_cast<int> (design->apMs[k] * 0.001f * s.sizeScale * static_cast<float> (sampleRate)));
        }
        snapNext = false;
        dampCoef = s.freeze ? 0.0f : s.darkness * 0.85f;
        // Freeze 中は揺れを止める (揺れの補間も、回るたびに響きを削るので)。急に止めると音程が跳ねるので、process で滑らかに移す
        modTarget = s.freeze ? 0.0f : (s.motion * s.motion * maxModSeconds + s.motion * 0.0005f) * static_cast<float> (sampleRate);
        inputTarget = s.freeze ? 0.0f : 1.0f;
        // 揺れの発振器は回転を重ねると大きさがずれるので、ブロックごとに 1 に戻す
        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            const float m = std::sqrt (lfoCos[k] * lfoCos[k] + lfoSin[k] * lfoSin[k]);
            if (m > 0.0f)
            {
                lfoCos[k] /= m;
                lfoSin[k] /= m;
            }
        }
    }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        inputGain += (inputTarget - inputGain) * inputSlew;
        modDepth += (modTarget - modDepth) * modSlew;
        if (std::abs (modDepth) < 1.0e-4f)
            modDepth = 0.0f;

        std::array<float, numLines> y{}, v{};
        float mono = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            const float c = lfoCos[k], s = lfoSin[k];
            lfoCos[k] = c * rotCos[k] - s * rotSin[k];
            lfoSin[k] = s * rotCos[k] + c * rotSin[k];
            if (lineStep[k] != 0.0f)
            {
                lineSamples[k] += lineStep[k];
                if ((lineStep[k] > 0.0f) == (lineSamples[k] >= lineTarget[k]))
                {
                    lineSamples[k] = lineTarget[k];
                    lineStep[k] = 0.0f;
                }
            }
            // 揺れが無く、長さが整数に落ち着いているとき (Freeze) は補間しない
            y[k] = (modDepth > 0.0f || lineStep[k] != 0.0f || lineSamples[k] - std::floor (lineSamples[k]) > 0.0f)
                       ? lines[k].read (lineSamples[k] + modDepth * (0.5f + 0.5f * lfoSin[k]))
                       : lines[k].readInt (static_cast<int> (lineSamples[k]));
            mono += y[k];
        }

        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            lowpass[k] = y[k] + dampCoef * (lowpass[k] - y[k]);
            v[k] = lowpass[k] * gain[k];
            if (design->loopAllpass)
                v[k] = loopAllpasses[k].process (v[k], 0.5f * settings.loopDiffusion);
        }
        hadamard (v);

        // Shimmer: 残響を 1 オクターブ上げて、ループに戻す (くり返すほど上がっていく)
        // 使っていないあいだも遅延線には入れ続ける (止めると、次に上げたときに昔の音が鳴る)
        const float sh = shimmerShifter.process (mono * 0.25f) * settings.shimmer * 0.5f;

        static constexpr std::array<float, numLines> inSign{1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f, -1.0f};
        static constexpr std::array<float, numLines> shSign{1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f};
        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            const float in = (i & 1) ? inR : inL;
            lines[k].push (safety (v[k] + inputGain * in * inSign[k] + sh * shSign[k]));
        }

        static constexpr std::array<float, numLines> signL{1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f};
        static constexpr std::array<float, numLines> signR{1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f, -1.0f};
        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            const auto k = static_cast<size_t> (i);
            l += y[k] * signL[k];
            r += y[k] * signR[k];
        }
        outL = l * outputScale;
        outR = r * outputScale;
    }

private:
    static void hadamard (std::array<float, numLines>& v) noexcept
    {
        for (int len = 1; len < numLines; len <<= 1)
            for (int i = 0; i < numLines; i += len << 1)
                for (int j = i; j < i + len; ++j)
                {
                    const auto a = static_cast<size_t> (j), b = static_cast<size_t> (j + len);
                    const float t = v[a];
                    v[a] = t + v[b];
                    v[b] = t - v[b];
                }
        constexpr float norm = 0.35355339f; // 1 / √8 でエネルギーを保つ
        for (auto& x : v)
            x *= norm;
    }

    /** ふだんは何もせず、Shimmer や Freeze で値が大きくなりすぎたときだけ頭を丸める (ループが発散しないように) */
    static float safety (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 1.5f)
            return x;
        const float over = a - 1.5f;
        return std::copysign (1.5f + over / (1.0f + over), x);
    }

    static constexpr float outputScale = 0.35f;
    float inputSlew = 0.002f; // Freeze の入れ切り (約 10 ms)。prepare でサンプルレートから求める
    float modSlew = 0.0002f;  // 揺れ幅の移り (約 100 ms)

    double sampleRate = 48000.0;
    const CharacterDesign* design = &characterDesigns[1];
    Settings settings;
    std::array<DelayLine, numLines> lines;
    std::array<Allpass, numLines> loopAllpasses;
    OctaveShifter shimmerShifter;
    std::array<float, numLines> lineSamples{}, lineTarget{}, lineStep{}, gain{}, lowpass{};
    bool snapNext = true;
    std::array<float, numLines> lfoCos{}, lfoSin{}, rotCos{}, rotSin{};
    float dampCoef = 0.0f, modDepth = 0.0f, modTarget = 0.0f;
    float inputGain = 1.0f, inputTarget = 1.0f;
};

} // namespace sora::dsp
