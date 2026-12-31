#pragma once

#include <algorithm>
#include <cmath>

namespace kowane::dsp
{

/**
    光学式コンプ (2A の挙動をまねたモデル。Issue #20)。操作は Peak Reduction だけ。

    実機 (LA-2A マニュアル) の性質のうち、次を入れる:
      - フィードバック型: 出力を見て、光 (EL パネル) の明るさを決める
      - Peak Reduction はサイドチェーンのゲイン。上げるほど閾値が下がり、圧縮も深くなる
      - アタック・リリース・レシオは操作できず、光学素子 (フォトセル) の性質で決まる
      - 2 段のリリース: 約 0.06 秒で半分戻り、残りは 0.5–5 秒かけて戻る
      - 記憶: 長く・深く圧縮したあとほど、遅い戻りがさらに遅くなる

    モデル:
      ゲイン g = 1 / (1 + G)。G はフォトセルの導電率 (光が当たるほど大きい)。
      G = 0.8 cFast + 0.2 cSlow。どちらも光 L = A(PeakReduction) × |出力| に、10 ms で追いつく。
      光が弱まると cFast は 30 ms、cSlow は 0.25–2 秒 (記憶が多いほど遅い) で戻る。
      フィードバックなので、強い入力では出力が入力のほぼ平方根に比例する (高いレベルで 2:1 に近い、なだらかな比)。

    メイクアップ (AUTO GAIN): 沈んだ量 (dB) の 3 秒の平均だけ持ち上げる。曲の途中で音量が揺れず、
    オン・オフで聴き比べても音量がほぼそろう。サイドチェーンには持ち上げる前の出力を使う。

    ステレオは左右の大きい方の絶対値でサイドチェーンを作り、同じゲインを両方にかける
*/
class OptoComp
{
public:
    static constexpr double attackSeconds = 0.010;
    static constexpr double fastReleaseSeconds = 0.030;
    static constexpr double slowReleaseMinSeconds = 0.25;
    static constexpr double slowReleaseMaxSeconds = 2.0;
    static constexpr float fastShare = 0.8f;
    /** 記憶が満ちる / 抜ける速さ。満ちる目標は、10 dB 沈んだとき (G = 2.16) に 1 */
    static constexpr double memoryChargeSeconds = 3.0;
    static constexpr double memoryDischargeSeconds = 15.0;
    static constexpr float memoryFullConductance = 2.1623f;
    static constexpr double makeupSeconds = 3.0;
    /** AUTO GAIN を切り替えたとき、持ち上げ量を移す時定数。切り替えの瞬間に音量が跳ねてクリックが出ないようにする */
    static constexpr double autoGainSwitchSeconds = 0.02;

    /** Peak Reduction の初期値。-18 dBFS (RMS) 前後の歌で 1–2 dB 沈む */
    static constexpr float defaultPeakReduction = 25.0f;

    /**
        Peak Reduction (0..100) からサイドチェーンのゲイン A を決める。
        25 で 1.5 (-18 dBFS の正弦波で約 1.4 dB 沈む)、100 で 128。0 では圧縮しない (10 未満は 0 へ直線で絞る)
    */
    static float sidechainGain (float peakReduction) noexcept
    {
        const float p = std::clamp (peakReduction, 0.0f, 100.0f);
        const float a = 1.5f * std::pow (128.0f / 1.5f, (p - 25.0f) / 75.0f);
        return a * std::min (1.0f, p / 10.0f);
    }

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        attack = coefficient (attackSeconds);
        fastRelease = coefficient (fastReleaseSeconds);
        memoryCharge = coefficient (memoryChargeSeconds);
        memoryDischarge = coefficient (memoryDischargeSeconds);
        makeupCoef = coefficient (makeupSeconds);
        switchCoef = coefficient (autoGainSwitchSeconds);
        reset();
    }

    void setPeakReduction (float p) noexcept { a = sidechainGain (p); }
    void setAutoGain (bool on) noexcept { autoGain = on; }

    /** 今のゲイン (持ち上げる前)。process の前に呼び、そのサンプルにかける */
    float gain() const noexcept { return 1.0f / (1.0f + conductance()); }

    /**
        今の持ち上げ量 (リニア)。AUTO GAIN がオフなら 1 に向かう。
        沈み量の長い平均 (makeupDb) はオフのあいだも追い続け、切り替えたときは autoGainSwitchSeconds でそこへ移る
    */
    float makeupGain() const noexcept { return std::pow (10.0f, appliedMakeupDb * 0.05f); }

    /** 今の沈み量 (dB, 0 以上) */
    float reductionDb() const noexcept { return 20.0f * std::log10 (1.0f + conductance()); }

    /**
        ゲインをかけたあとの出力 (持ち上げる前) の、左右の大きい方の絶対値を渡し、光学素子の状態を 1 サンプル進める
    */
    void update (float outputDetector) noexcept
    {
        const float light = a * outputDetector;
        cFast += (light - cFast) * (light > cFast ? attack : fastRelease);

        const double slowSeconds = slowReleaseMinSeconds + (slowReleaseMaxSeconds - slowReleaseMinSeconds) * memory;
        const float slowRelease = coefficient (slowSeconds);
        cSlow += (light - cSlow) * (light > cSlow ? attack : slowRelease);

        const float target = std::min (1.0f, conductance() / memoryFullConductance);
        memory += (target - memory) * (target > memory ? memoryCharge : memoryDischarge);

        makeupDb += (reductionDb() - makeupDb) * makeupCoef;
        appliedMakeupDb += ((autoGain ? makeupDb : 0.0f) - appliedMakeupDb) * switchCoef;
    }

    void reset() noexcept
    {
        cFast = cSlow = memory = 0.0f;
        makeupDb = appliedMakeupDb = 0.0f;
    }

private:
    float conductance() const noexcept { return fastShare * cFast + (1.0f - fastShare) * cSlow; }
    float coefficient (double seconds) const noexcept
    {
        return static_cast<float> (1.0 - std::exp (-1.0 / (seconds * fs)));
    }

    double fs = 48000.0;
    float a = sidechainGain (defaultPeakReduction);
    bool autoGain = true;
    float attack = 0.0f, fastRelease = 0.0f, memoryCharge = 0.0f, memoryDischarge = 0.0f, makeupCoef = 0.0f, switchCoef = 0.0f;
    float cFast = 0.0f, cSlow = 0.0f, memory = 0.0f, makeupDb = 0.0f, appliedMakeupDb = 0.0f;
};

} // namespace kowane::dsp
