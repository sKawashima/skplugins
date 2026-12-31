#pragma once

#include "Svf.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kowane::dsp
{

/**
    De-esser (Issue #20)。マルチバンドコンプの形で、4–12 kHz を 3 つの帯域 (4–6 / 6–8.5 / 8.5–12 kHz) に分け、
    それぞれを別々に下げる。4 kHz 未満と 12 kHz 以上には触れない。

    - 分け方: Linkwitz-Riley 4 次 (2 次のバターワースを 2 段)。分けたものを足すと 2 次のオールパスになるので、
      低い側の帯域には、それより上の分け目と同じオールパスを通して位相をそろえる。下げていないときは振幅が平らに戻る
    - 判定: 各帯域のエネルギーと、De-esser に入る音全体のエネルギーの比 (突出度, dB)。録音レベルに左右されにくい。
      帯域のエネルギーは、音を変える側の分け方ではなく、各帯域の中心に合わせた鋭いバンドパス (Q 2.5) で測る。
      半オクターブ幅を Linkwitz-Riley で切った帯域は、中心でも約 -7 dB しか通らず隣との差も 3 dB ほどなので、
      それで測るとサ行のある帯域を見分けられない
    - 下げる量: Amount × slopePerDb × (突出度 - thresholdDb)。上限 maxReductionDb。Amount 0 では下げない
    - 先読みなし (遅延 0)
    - ステレオは左右それぞれで判定し、帯域ごとに大きい方の量で両方を下げる
*/
class DeEsser
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int numSplits = 4;
    static constexpr int numBands = 3;
    static constexpr std::array<double, numSplits> splitHz{4000.0, 6000.0, 8500.0, 12000.0};
    static constexpr double butterworthQ = 0.70710678118654752;
    /** 判定用のバンドパスの中心 (各帯域の両端の幾何平均) と Q */
    static constexpr std::array<double, numBands> detectHz{4898.98, 7141.43, 10099.5};
    static constexpr double detectQ = 2.5;

    static constexpr double attackSeconds = 0.001;
    static constexpr double releaseSeconds = 0.060;
    /** これより突出したら下げはじめる (帯域のエネルギー / 全体のエネルギー, dB) */
    static constexpr float thresholdDb = -12.0f;
    /** Amount 100% で、突出度 1 dB あたり何 dB 下げるか */
    static constexpr float slopePerDb = 0.8f;
    static constexpr float maxReductionDb = 6.0f;

    void prepare (double sampleRate) noexcept
    {
        for (auto& ch : channels)
        {
            for (int i = 0; i < numSplits; ++i)
            {
                for (auto& f : ch.lp[static_cast<std::size_t> (i)])
                    f.set (splitHz[static_cast<std::size_t> (i)], sampleRate, butterworthQ);
                for (auto& f : ch.hp[static_cast<std::size_t> (i)])
                    f.set (splitHz[static_cast<std::size_t> (i)], sampleRate, butterworthQ);
            }
            for (int b = 0; b < numBands; ++b)
                ch.detect[static_cast<std::size_t> (b)].set (detectHz[static_cast<std::size_t> (b)], sampleRate, detectQ);
            // 低い帯域ほど、それより上の分け目のオールパスを通す
            //   4 kHz 未満: 6 / 8.5 / 12 kHz, 4–6: 8.5 / 12 kHz, 6–8.5: 12 kHz
            int n = 0;
            for (int band = 0; band < numBands; ++band)
                for (int split = band + 1; split < numSplits; ++split)
                    ch.ap[static_cast<std::size_t> (n++)].set (splitHz[static_cast<std::size_t> (split)], sampleRate,
                                                               butterworthQ);
        }
        attack = static_cast<float> (1.0 - std::exp (-1.0 / (attackSeconds * sampleRate)));
        release = static_cast<float> (1.0 - std::exp (-1.0 / (releaseSeconds * sampleRate)));
        reset();
    }

    /** 0..1 */
    void setAmount (float a) noexcept { amount = std::clamp (a, 0.0f, 1.0f); }

    /** 1 サンプル分。frame[ch] を書き換える */
    void process (float* frame, int numChannels) noexcept
    {
        numChannels = std::min (numChannels, maxChannels);
        std::array<Split, maxChannels> parts{};
        std::array<float, numBands> reduction{};

        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = channels[static_cast<std::size_t> (c)];
            const float x = frame[c];
            auto& p = parts[static_cast<std::size_t> (c)];
            p = split (ch, x);

            ch.fullEnergy = follow (ch.fullEnergy, x * x);
            for (int b = 0; b < numBands; ++b)
            {
                auto& e = ch.bandEnergy[static_cast<std::size_t> (b)];
                // 正規化したバンドパス (中心で 1)
                const float v = static_cast<float> (1.0 / detectQ) * ch.detect[static_cast<std::size_t> (b)].process (x).bp;
                e = follow (e, v * v);
                reduction[static_cast<std::size_t> (b)] =
                    std::max (reduction[static_cast<std::size_t> (b)], reductionDb (e, ch.fullEnergy));
            }
        }

        std::array<float, numBands> gains{};
        for (int b = 0; b < numBands; ++b)
        {
            lastReductionDb[static_cast<std::size_t> (b)] = reduction[static_cast<std::size_t> (b)];
            gains[static_cast<std::size_t> (b)] = std::pow (10.0f, -reduction[static_cast<std::size_t> (b)] * 0.05f);
        }

        for (int c = 0; c < numChannels; ++c)
        {
            const auto& p = parts[static_cast<std::size_t> (c)];
            float y = p.low + p.top;
            for (int b = 0; b < numBands; ++b)
                y += gains[static_cast<std::size_t> (b)] * p.band[static_cast<std::size_t> (b)];
            frame[c] = y;
        }
    }

    /** 突出度から下げる量 (dB, 0 以上) を決める */
    float reductionDb (float bandEnergy, float fullEnergy) const noexcept
    {
        if (amount <= 0.0f || bandEnergy <= 1.0e-12f || fullEnergy <= 1.0e-12f)
            return 0.0f;
        const float excessDb = 10.0f * std::log10 (bandEnergy / fullEnergy);
        const float over = excessDb - thresholdDb;
        if (over <= 0.0f)
            return 0.0f;
        return std::min (maxReductionDb, amount * slopePerDb * over);
    }

    /** 直前のサンプルで、各帯域を何 dB 下げたか (画面の表示用) */
    const std::array<float, numBands>& reductionsDb() const noexcept { return lastReductionDb; }

    void reset() noexcept
    {
        for (auto& ch : channels)
        {
            for (auto& s : ch.lp)
                for (auto& f : s)
                    f.reset();
            for (auto& s : ch.hp)
                for (auto& f : s)
                    f.reset();
            for (auto& f : ch.ap)
                f.reset();
            for (auto& f : ch.detect)
                f.reset();
            ch.fullEnergy = 0.0f;
            ch.bandEnergy.fill (0.0f);
        }
        lastReductionDb.fill (0.0f);
    }

private:
    struct Split
    {
        float low = 0.0f;
        std::array<float, numBands> band{};
        float top = 0.0f;
    };

    struct Channel
    {
        std::array<std::array<Svf, 2>, numSplits> lp{}, hp{};
        std::array<Svf, 6> ap{}; // 3 + 2 + 1
        std::array<Svf, numBands> detect{};
        float fullEnergy = 0.0f;
        std::array<float, numBands> bandEnergy{};
    };

    static float lr4 (std::array<Svf, 2>& f, float x) noexcept { return f[1].process (f[0].process (x).lp).lp; }
    static float lr4High (std::array<Svf, 2>& f, float x) noexcept
    {
        return f[1].process (f[0].process (x).hp).hp;
    }

    Split split (Channel& ch, float x) noexcept
    {
        Split s;
        // 4 kHz で分け、上側を 6 / 8.5 / 12 kHz で順に分ける
        float rest = x;
        std::array<float, numSplits> lows{};
        for (int i = 0; i < numSplits; ++i)
        {
            lows[static_cast<std::size_t> (i)] = lr4 (ch.lp[static_cast<std::size_t> (i)], rest);
            rest = lr4High (ch.hp[static_cast<std::size_t> (i)], rest);
        }
        s.top = rest;

        // 低い側の帯域に、それより上の分け目のオールパスを通す (prepare と同じ順)
        int n = 0;
        s.low = lows[0];
        for (int split = 1; split < numSplits; ++split)
            s.low = ch.ap[static_cast<std::size_t> (n++)].allpass (s.low);
        for (int band = 0; band < numBands; ++band)
        {
            float v = lows[static_cast<std::size_t> (band + 1)];
            for (int split = band + 2; split < numSplits; ++split)
                v = ch.ap[static_cast<std::size_t> (n++)].allpass (v);
            s.band[static_cast<std::size_t> (band)] = v;
        }
        return s;
    }

    float follow (float env, float x) const noexcept { return env + (x - env) * (x > env ? attack : release); }

    std::array<Channel, maxChannels> channels{};
    float amount = 0.3f, attack = 0.0f, release = 0.0f;
    std::array<float, numBands> lastReductionDb{};
};

} // namespace kowane::dsp
