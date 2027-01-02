#pragma once

#include "CurveData.h"
#include "TrimData.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace shime::dsp
{

/** モード。値はパラメータ mode の選択肢の並び (保存するので、並びを変えない) */
enum class Mode
{
    twoA = 0,
    threeA = 1,
    seventySix = 2,
    seventySixAll = 3,
};

inline constexpr int numModes = 4;

/** 0 VU。CLA の説明書の基準 (-18 dBFS = +4 dBu)。Link の持ち上げ量と、モードのそろえ方の基準にする */
inline constexpr float referenceLevelDb = -18.0f;

/** 閾値からの距離 (dB) に対する沈み量 (dB) の表 (CurveData.h と同じ刻み) を、線形補間で引く */
class GainCurve
{
public:
    using Table = std::array<float, data::curvePoints>;

    explicit constexpr GainCurve (const Table& t) noexcept : table (t) {}

    /** 閾値からの距離 overDb に対する沈み量 (dB、0 以上) */
    float reductionDb (float overDb) const noexcept
    {
        const float x = overDb - data::curveFirstDb;
        if (x <= 0.0f)
            return table[0];
        const int last = data::curvePoints - 1;
        if (x >= static_cast<float> (last))
        {
            // 表の外は、最後の 1 dB の傾きで伸ばす
            const float slope = table[static_cast<size_t> (last)] - table[static_cast<size_t> (last - 1)];
            return table[static_cast<size_t> (last)] + slope * (x - static_cast<float> (last));
        }
        const int i = static_cast<int> (x);
        const float f = x - static_cast<float> (i);
        const float a = table[static_cast<size_t> (i)], b = table[static_cast<size_t> (i + 1)];
        return a + (b - a) * f;
    }

    /**
        フィードバック型 (出力を見て沈める) に直した表。元の表は「入力の閾値からの距離 → 沈み量」なので、
        検出が見る大きさは「入力の距離 - 沈み量」になる。その大きさに対する沈み量を、同じ刻みで引けるようにする。
        釣り合ったとき (正弦波を入れ続けたとき) の沈み方は、元の表と同じになる
    */
    GainCurve feedbackForm() const noexcept
    {
        Table t{};
        for (int i = 0; i < data::curvePoints; ++i)
        {
            // 入力の距離 d に対して d - reductionDb (d) は増える一方 (比が有限) なので、二分法で d を探す
            const float target = data::curveFirstDb + static_cast<float> (i);
            float lo = data::curveFirstDb - 10.0f, hi = data::curveFirstDb + 2000.0f;
            for (int k = 0; k < 60; ++k)
            {
                const float mid = 0.5f * (lo + hi);
                (mid - reductionDb (mid) < target ? lo : hi) = mid;
            }
            t[static_cast<size_t> (i)] = reductionDb (0.5f * (lo + hi));
        }
        return GainCurve (t);
    }

    /** 沈み量が gr (dB) になる、閾値からの距離 (dB)。表は単調に増えるので二分法で探す */
    float overForReduction (float gr) const noexcept
    {
        float lo = data::curveFirstDb, hi = data::curveFirstDb + 200.0f;
        for (int i = 0; i < 40; ++i)
        {
            const float mid = 0.5f * (lo + hi);
            (reductionDb (mid) < gr ? lo : hi) = mid;
        }
        return 0.5f * (lo + hi);
    }

private:
    Table table;
};

inline GainCurve curveFor (Mode m) noexcept
{
    switch (m)
    {
    case Mode::twoA:
        return GainCurve (data::curve2A);
    case Mode::threeA:
        return GainCurve (data::curve3A);
    case Mode::seventySix:
        return GainCurve (data::curve76);
    case Mode::seventySixAll:
        return GainCurve (data::curve76All);
    }
    return GainCurve (data::curve2A);
}

/** Reduction (0..100) に対する 2A の閾値 (dBFS)。CLA-2A の Peak Reduction と同じ目盛り (Issue #36) */
inline float threshold2A (float reduction) noexcept
{
    const float x = std::clamp (reduction, 0.0f, 100.0f) / 5.0f;
    const int i = std::min (static_cast<int> (x), 19);
    const float f = x - static_cast<float> (i);
    const float a = data::threshold2A[static_cast<size_t> (i)], b = data::threshold2A[static_cast<size_t> (i + 1)];
    return a + (b - a) * f;
}

/**
    モード m の、Reduction に対する閾値 (dBFS)。
    どのモードでも同じ Reduction で同じくらいかかるように (Issue #36)、0 VU の正弦波の沈み量を 2A にそろえる。
    2A が 0 VU で 3 dB 未満しか沈めない (閾値が 0 VU より上の) ところでは、閾値そのものをそろえる。
    閾値は沈み量が 3 dB になる大きさなので、二つのそろえ方は 0 VU で 3 dB 沈むところでつながる
*/
inline float untrimmedThresholdFor (Mode m, float reduction) noexcept
{
    const float t2a = threshold2A (reduction);
    if (m == Mode::twoA)
        return t2a;
    const auto c2a = curveFor (Mode::twoA);
    const auto cm = curveFor (m);
    if (t2a < referenceLevelDb)
        return referenceLevelDb - cm.overForReduction (c2a.reductionDb (referenceLevelDb - t2a));
    // 表は閾値 (距離 0) でちょうど 3 dB とは限らない (モードで 2.8〜3.1 dB) ので、
    // 2A と沈み量が一致する点 (距離 0) で二つのそろえ方がつながるように、モードの表の上のずれを足す
    return t2a - cm.overForReduction (c2a.reductionDb (0.0f));
}

/**
    untrimmedThresholdFor に、TrimData.h の補正を足したもの。
    表は 1 kHz の正弦波を入れ続けたときの沈み方だが、実際の検出 (包絡線のさざ波・フィードバック・音色) を通すと
    0 VU での沈み量が表から少しずれる。そのずれを、Reduction 1 刻みで閾値をずらして打ち消す
*/
inline float thresholdFor (Mode m, float reduction) noexcept
{
    const float x = std::clamp (reduction, 0.0f, 100.0f);
    const int i = std::min (static_cast<int> (x), 99);
    const float f = x - static_cast<float> (i);
    const auto& t = data::thresholdTrim[static_cast<size_t> (m)];
    const float a = t[static_cast<size_t> (i)], b = t[static_cast<size_t> (i + 1)];
    return untrimmedThresholdFor (m, reduction) + a + (b - a) * f;
}

/** モード m・Reduction で、0 VU の 1 kHz の正弦波を沈める量 (dB)。Link がオンのとき、この分を持ち上げる */
inline float referenceReductionDb (Mode m, float reduction) noexcept
{
    return curveFor (m).reductionDb (referenceLevelDb - untrimmedThresholdFor (m, reduction));
}

} // namespace shime::dsp
