#pragma once

#include "GainCurve.h"

#include <skp/dsp/biquad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numbers>

namespace shime::dsp
{

/**
    1 つのモードの、かかり方と音色を決める値。初期値は modeDefaults() にあり、
    CLA の書き出しと数値で比べて合わせた (Issue #36。測り方は plugins/shime-comp/tools/)
*/
struct VoiceParams
{
    // 検出 (フィードフォワード。入力の左右の大きい方の絶対値を、2 つの包絡線で追う)
    /**
        包絡線を dB の上で追うか (1) 、振幅のまま追うか (0)。
        dB の上で追うと、戻る速さが沈み量によらない (光学式。CLA-2A / 3A は深いほどむしろ速く戻る)。
        振幅のまま追うと、深く沈むほど長く戻る (76。CLA-76 は沈み量に比例して戻りが長い)
    */
    float dbDomain = 0.0f;
    /**
        出力を見て沈めるか (1。フィードバック型の LA-2A / LA-3A / 1176 と同じ) 、入力を見るか (0)。
        フィードバックだと、深く沈めたあとほど検出が暗くなり、速く戻る (CLA-2A / 3A の戻り方)
    */
    float feedback = 0.0f;
    /** dB の上で追うとき、先に振幅のピークを保つ時間 (正弦波の山と山のあいだを埋める。短いほど低域が歪む) */
    float rippleSeconds = 0.01f;
    /** 検出の遅れ。76 All の最初のトランジェントの遅れを狙って試したが、合わせ込みでは 0 が CLA に最も近かった */
    float delaySeconds = 0.0f;
    float attackSeconds = 0.01f;
    /** 遅い包絡線が追いつく時定数 (短いバーストほど浅くしかかからない癖) */
    float slowAttackSeconds = 0.01f;
    /** 速い包絡線が戻る時定数 */
    float fastReleaseSeconds = 0.06f;
    /** 遅い包絡線が戻る時定数。記憶 (memory) が 0 のとき min、1 のとき max */
    float slowReleaseMinSeconds = 0.5f;
    float slowReleaseMaxSeconds = 2.0f;
    /** 検出の値に占める遅い包絡線の割合 (0..1) */
    float slowShare = 0.2f;
    /** 記憶が満ちる / 抜ける時定数。満ちる目標は、沈み量が memoryFullDb のとき 1 */
    float memoryChargeSeconds = 2.0f;
    float memoryDischargeSeconds = 10.0f;
    float memoryFullDb = 10.0f;
    /**
        閾値が 10 dB 深い (Peak Reduction が高い) ごとに、戻る時定数 / 立ち上がりの時定数に掛ける倍率。
        閾値 -24 dBFS で 1 倍。CLA-2A / 3A は深くかけるほど速く戻る (Yu & Fazekas 2025 も、
        LA-2A の時定数が Peak Reduction で指数関数的に変わると報告している)
    */
    float releaseSlope = 1.0f;
    float attackSlope = 1.0f;

    // サイドチェーンのフィルター (ベル)。CLA-2A の HiFreq 50 で、5 kHz 前後を強く検出する癖
    float sidechainFreq = 5000.0f;
    float sidechainGainDb = 0.0f;
    float sidechainQ = 0.7f;

    // 音色
    /**
        2 次の倍音の量 (y = x + h2 · |x|^1.5 から直流を除いたもの)。
        x² だと倍音が大きさ 1 dB あたり 1 dB 増えるが、CLA は 0.4–0.5 dB ほどしか増えないので、1.5 乗にする
    */
    float h2 = 0.0f;
    /** 出力の高域の傾き (ハイシェルフ) */
    float shelfFreq = 10000.0f;
    float shelfGainDb = 0.0f;
};

/**
    モードごとの値。CLA-2A / CLA-3A / CLA-76 (Bluey、Attack 3・Release 4、4:1 と All) の書き出しに、
    plugins/shime-comp/tools/fit.py で合わせた (Issue #36)。閾値を 3 通り変えた書き出しをまとめて比べ、
    静的な沈み方・アタック・2 段のリリース・長く圧縮したあとの戻り・周波数ごとのかかり方・2 次の倍音を合わせている。
    高域の傾きだけは、圧縮していないときの周波数特性から決めた
*/
inline VoiceParams modeDefaults (Mode m) noexcept
{
    VoiceParams p;
    p.feedback = 1.0f; // 4 モードとも、フィードバック型のほうが CLA に近かった
    switch (m)
    {
    case Mode::twoA:
        p.attackSeconds = 0.0200f;
        p.slowAttackSeconds = 0.230f;
        p.fastReleaseSeconds = 0.478f;
        p.slowReleaseMinSeconds = 1.00f;
        p.slowReleaseMaxSeconds = 1.63f;
        p.slowShare = 0.349f;
        p.memoryChargeSeconds = 1.75f;
        p.memoryDischargeSeconds = 1.43f;
        p.memoryFullDb = 6.63f;
        p.releaseSlope = 0.257f;
        p.attackSlope = 0.869f;
        p.sidechainFreq = 5270.0f;
        p.sidechainGainDb = 5.08f;
        p.sidechainQ = 0.716f;
        p.h2 = 0.0139f;
        p.shelfFreq = 8000.0f;
        p.shelfGainDb = -0.9f;
        break;
    case Mode::threeA:
        p.dbDomain = 1.0f;
        p.rippleSeconds = 0.0051f;
        p.attackSeconds = 0.00501f;
        p.slowAttackSeconds = 0.185f;
        p.fastReleaseSeconds = 0.0715f;
        p.slowReleaseMinSeconds = 1.00f;
        p.slowReleaseMaxSeconds = 4.60f;
        p.slowShare = 0.740f;
        // 少しでも沈むと記憶がすぐ満ち、数分かけて抜ける (遅い戻りは、ほぼいつも 4.6 秒)
        p.memoryChargeSeconds = 2.34f;
        p.memoryDischargeSeconds = 370.0f;
        p.memoryFullDb = 0.01f;
        p.releaseSlope = 0.0879f;
        p.attackSlope = 0.984f;
        p.sidechainFreq = 2950.0f;
        p.sidechainGainDb = 1.62f;
        p.sidechainQ = 0.517f;
        p.h2 = 0.0f;
        p.shelfFreq = 10000.0f;
        p.shelfGainDb = 0.9f;
        break;
    case Mode::seventySix:
        p.attackSeconds = 0.00781f;
        p.slowAttackSeconds = 0.195f;
        p.fastReleaseSeconds = 4.52f;
        // 記憶が満ちるほど (深く長く沈めるほど) 遅い包絡線が速く戻る
        p.slowReleaseMinSeconds = 11.4f;
        p.slowReleaseMaxSeconds = 0.190f;
        p.slowShare = 0.234f;
        p.memoryChargeSeconds = 2.79f;
        p.memoryDischargeSeconds = 214.0f;
        p.memoryFullDb = 26.6f;
        p.h2 = 0.0160f;
        p.shelfFreq = 12000.0f;
        p.shelfGainDb = -1.2f;
        break;
    case Mode::seventySixAll:
        p.attackSeconds = 0.00779f;
        p.slowAttackSeconds = 0.382f;
        p.fastReleaseSeconds = 0.851f;
        p.slowReleaseMinSeconds = 1.16f;
        p.slowReleaseMaxSeconds = 1.00f;
        p.slowShare = 0.481f;
        p.memoryChargeSeconds = 0.670f;
        p.memoryDischargeSeconds = 2.80f;
        p.memoryFullDb = 14.8f;
        p.h2 = 0.0165f;
        p.shelfFreq = 12000.0f;
        p.shelfGainDb = -1.2f;
        break;
    }
    return p;
}

/** 時定数 seconds の 1 次の平滑化の係数 */
inline float smoothingCoefficient (double seconds, double sampleRate) noexcept
{
    return static_cast<float> (1.0 - std::exp (-1.0 / (std::max (seconds, 1.0e-6) * sampleRate)));
}

/**
    1 つのモードの圧縮と音色。左右で 1 つの検出を使い (リンク)、同じゲインを両方にかける。
    フィードフォワードなので、ほかのモードが鳴っているあいだも入力だけで状態を進められ、切り替えで途切れない
*/
class Voice
{
public:
    void setParams (const VoiceParams& p) noexcept { params = p; }
    const VoiceParams& getParams() const noexcept { return params; }
    void setCurve (GainCurve c) noexcept
    {
        curve = c;
        feedbackCurve = c.feedbackForm();
    }

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        ripple = smoothingCoefficient (params.rippleSeconds, fs);
        delaySamples = std::clamp (static_cast<int> (std::lround (params.delaySeconds * fs)), 0, maxDelay - 1);
        useDb = params.dbDomain > 0.5f;
        useFeedback = params.feedback > 0.5f;
        memoryCharge = smoothingCoefficient (params.memoryChargeSeconds, fs);
        memoryDischarge = smoothingCoefficient (params.memoryDischargeSeconds, fs);
        dcCoef = smoothingCoefficient (1.0 / (2.0 * std::numbers::pi * 5.0), fs);
        sidechain = skp::dsp::makeBell (params.sidechainFreq, params.sidechainGainDb, params.sidechainQ, fs);
        shelf = skp::dsp::makeHighShelf (params.shelfFreq, params.shelfGainDb, skp::dsp::butterworthQ, fs);
        calibrate();
        updateTimes (thresholdDb);
        reset();
    }

    void reset() noexcept
    {
        envFast = envSlow = useDb ? floorDb() : 0.0f;
        memory = peak = 0.0f;
        grDb = 0.0f;
        lastGain = 1.0f;
        delayLine.fill (0.0f);
        delayWrite = 0;
        for (auto& s : scState)
            s.reset();
        for (auto& s : shelfState)
            s.reset();
        dc = {};
    }

    /** 閾値 (dBFS、1 kHz の正弦波のピーク)。reset の前に決めておくと、dB の上で追う包絡線をその閾値の下から始める */
    void setThreshold (float db) noexcept
    {
        thresholdDb = db;
        if (std::abs (db - timesThresholdDb) > 0.05f)
            updateTimes (db);
    }

    /** 1 サンプルの入力 (channels 本) で検出を進め、そのサンプルにかけるゲイン (リニア) を返す */
    float detect (const float* x, int channels) noexcept
    {
        float level = 0.0f;
        for (int c = 0; c < channels; ++c)
            level = std::max (level, std::abs (scState[static_cast<size_t> (c)].process (sidechain, x[c])));
        // フィードバック型は、ひとつ前のサンプルのゲインをかけた後の大きさ (出力) を見る
        if (useFeedback && ! calibrating)
            level *= lastGain;
        lastGain = follow (level);
        return lastGain;
    }

    /** 今の沈み量 (dB、0 以上) */
    float reductionDb() const noexcept { return grDb; }

    /** 圧縮したあと (Link で持ち上げる前) の 1 サンプルに、このモードの音色 (2 次の倍音と高域の傾き) をつける */
    float colour (float x, int channel) noexcept
    {
        const auto c = static_cast<size_t> (channel);
        float y = x;
        if (params.h2 != 0.0f)
        {
            const float a = std::abs (x);
            const float v = a * std::sqrt (a);
            dc[c] += (v - dc[c]) * dcCoef;
            y += params.h2 * (v - dc[c]);
        }
        return shelfState[c].process (shelf, y);
    }

private:
    static constexpr int maxDelay = 2048;
    static constexpr float slopeReferenceDb = -24.0f;
    /** 時定数を閾値で変えるのは、合わせ込みに使った書き出しの閾値の範囲 (-31〜-17 dBFS) の中だけ。外は端の値のまま */
    static constexpr float slopeMinDb = -31.0f, slopeMaxDb = -17.0f;

    static constexpr int numOffsets = 8;

    /** 閾値 t での、時定数を変える段数 (slopeReferenceDb で 0、10 dB 深いごとに 1) */
    static float slopeSteps (float t) noexcept { return (slopeReferenceDb - std::clamp (t, slopeMinDb, slopeMaxDb)) / 10.0f; }

    /** offsets[k] を測った閾値 */
    static float offsetPointDb (int k) noexcept
    {
        return slopeMinDb + (slopeMaxDb - slopeMinDb) * static_cast<float> (k) / static_cast<float> (numOffsets - 1);
    }

    /** 閾値 t に合わせて、時定数の係数と検出の目盛り (時定数で変わるので、calibrate で測った値を補間する) を求め直す */
    void updateTimes (float t) noexcept
    {
        timesThresholdDb = t;
        const float steps = slopeSteps (t);
        releaseScale = std::pow (std::max (params.releaseSlope, 0.01f), steps);
        const float attackScale = std::pow (std::max (params.attackSlope, 0.01f), steps);
        attack = smoothingCoefficient (params.attackSeconds * attackScale, fs);
        slowAttack = smoothingCoefficient (params.slowAttackSeconds * attackScale, fs);
        fastRelease = smoothingCoefficient (params.fastReleaseSeconds * releaseScale, fs);

        const float x = (std::clamp (t, slopeMinDb, slopeMaxDb) - slopeMinDb) / (slopeMaxDb - slopeMinDb) * static_cast<float> (numOffsets - 1);
        const int i = std::min (static_cast<int> (x), numOffsets - 2);
        const float f = x - static_cast<float> (i);
        detectorOffsetDb = offsets[static_cast<size_t> (i)] + (offsets[static_cast<size_t> (i + 1)] - offsets[static_cast<size_t> (i)]) * f;
    }

    float floorDb() const noexcept { return thresholdDb - detectorOffsetDb - 30.0f; }

    float follow (float level) noexcept
    {
        if (delaySamples > 0)
        {
            delayLine[static_cast<size_t> (delayWrite)] = level;
            level = delayLine[static_cast<size_t> ((delayWrite - delaySamples + maxDelay) % maxDelay)];
            delayWrite = (delayWrite + 1) % maxDelay;
        }

        float in = level;
        if (useDb)
        {
            peak = level > peak ? level : peak + (level - peak) * ripple;
            in = std::max (20.0f * std::log10 (std::max (peak, 1.0e-9f)), calibrating ? -200.0f : floorDb());
        }
        envFast += (in - envFast) * (in > envFast ? attack : fastRelease);
        const double slowSeconds = params.slowReleaseMinSeconds
                                   + (params.slowReleaseMaxSeconds - params.slowReleaseMinSeconds) * memory;
        envSlow += (in - envSlow) * (in > envSlow ? slowAttack : smoothingCoefficient (slowSeconds * releaseScale, fs));
        const float env = (1.0f - params.slowShare) * envFast + params.slowShare * envSlow;

        const float levelDb = (useDb ? env : 20.0f * std::log10 (std::max (env, 1.0e-9f))) + detectorOffsetDb;
        grDb = (useFeedback && ! calibrating ? feedbackCurve : curve).reductionDb (levelDb - thresholdDb);

        if (! calibrating)
        {
            const float target = std::min (1.0f, grDb / std::max (params.memoryFullDb, 0.1f));
            memory += (target - memory) * (target > memory ? memoryCharge : memoryDischarge);
        }
        return std::pow (10.0f, -grDb * 0.05f);
    }

    /**
        検出の値を、1 kHz の正弦波のピークと同じ目盛りにそろえる差 (dB) を求める。
        表 (CurveData.h) は正弦波のピークで測ったので、包絡線の追い方が変わっても閾値の意味が変わらないようにする
    */
    /**
        目盛りはサンプルレートと値 (VoiceParams) だけで決まる。インスタンスやモードの数だけ測り直すと
        prepareToPlay が重くなるので、最近の結果を覚えておき、同じ条件なら使い回す。
        prepare (オーディオスレッドではない) からしか呼ばないので、ロックしてよい
    */
    struct CalibrationEntry
    {
        double fs = 0.0;
        VoiceParams params{};
        std::array<float, numOffsets> offsets{};
    };
    static constexpr int calibrationCacheSize = 16;

    static bool sameParams (const VoiceParams& a, const VoiceParams& b) noexcept
    {
        static_assert (sizeof (VoiceParams) % sizeof (float) == 0, "VoiceParams は float だけを並べる");
        return std::memcmp (&a, &b, sizeof (VoiceParams)) == 0;
    }

    void calibrate() noexcept
    {
        static std::mutex cacheLock;
        static std::array<CalibrationEntry, calibrationCacheSize> cache{};
        static int cacheNext = 0;
        {
            const std::lock_guard<std::mutex> lock (cacheLock);
            for (const auto& e : cache)
                if (e.fs == fs && sameParams (e.params, params))
                {
                    offsets = e.offsets;
                    return;
                }
        }
        measureOffsets();
        const std::lock_guard<std::mutex> lock (cacheLock);
        cache[static_cast<size_t> (cacheNext)] = {fs, params, offsets};
        cacheNext = (cacheNext + 1) % calibrationCacheSize;
    }

    void measureOffsets() noexcept
    {
        const float savedThreshold = thresholdDb;
        calibrating = true;
        // 包絡線が落ち着くまで (遅い方の時定数の 8 倍、1〜10 秒) 流し、最後の 0.2 秒の平均を取る
        const double settle = std::clamp (8.0 * std::max (params.slowAttackSeconds, params.attackSeconds) + 0.5, 1.0, 10.0);
        const int n = static_cast<int> (settle * fs);
        const int from = n - static_cast<int> (0.2 * fs);
        // 時定数が閾値で変わらないなら、1 回だけ測ればよい
        const bool varies = std::abs (params.releaseSlope - 1.0f) > 1.0e-4f || std::abs (params.attackSlope - 1.0f) > 1.0e-4f;
        for (int k = 0; k < numOffsets; ++k)
        {
            if (k > 0 && ! varies)
            {
                measured[static_cast<size_t> (k)] = measured[0];
                continue;
            }
            offsets.fill (0.0f);
            updateTimes (offsetPointDb (k));
            thresholdDb = 0.0f;
            reset();
            double sum = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float x = static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / fs));
                detect (&x, 1);
                const float env = (1.0f - params.slowShare) * envFast + params.slowShare * envSlow;
                if (i >= from)
                    sum += useDb ? env : 20.0f * std::log10 (std::max (env, 1.0e-9f));
            }
            measured[static_cast<size_t> (k)] = static_cast<float> (-sum / (n - from));
        }
        offsets = measured;
        calibrating = false;
        thresholdDb = savedThreshold;
    }

    VoiceParams params;
    GainCurve curve{data::curve2A}, feedbackCurve{data::curve2A};
    double fs = 48000.0;
    float attack = 0.0f, slowAttack = 0.0f, ripple = 0.0f, fastRelease = 0.0f, memoryCharge = 0.0f, memoryDischarge = 0.0f,
          dcCoef = 0.0f;
    float detectorOffsetDb = 0.0f, thresholdDb = 0.0f, timesThresholdDb = 1000.0f, releaseScale = 1.0f;
    std::array<float, numOffsets> offsets{}, measured{};
    float envFast = 0.0f, envSlow = 0.0f, memory = 0.0f, peak = 0.0f, grDb = 0.0f;
    float lastGain = 1.0f;
    bool useDb = false, useFeedback = false, calibrating = false;
    int delaySamples = 0, delayWrite = 0;
    std::array<float, maxDelay> delayLine{};
    skp::dsp::BiquadCoefficients sidechain, shelf;
    std::array<skp::dsp::BiquadState, 2> scState{}, shelfState{};
    std::array<float, 2> dc{};
};

} // namespace shime::dsp
