#!/usr/bin/env python3
"""CLA の掃引 (sweep.json) の書き出しを analyze した結果から、src/core/CurveData.h を作る (#36)。

    m analyze --timeline $O/timeline.json --out $O/sweep.json $O/sweep/*.wav
    build/measure/venv/bin/python -I plugins/shime-comp/tools/make_curves.py $O/sweep.json > plugins/shime-comp/src/core/CurveData.h

使うのは 1 kHz の正弦波の階段 (level_steps_1k。-40〜0 dBFS、2 dB 刻み) のゲインだけ。
- 閾値は、沈み量が 3 dB になる入力の大きさ (階段の間は線形補間)
- 表 (閾値からの距離 → 沈み量) は、閾値が -38 dBFS より上の書き出しを、閾値をそろえて重ね、1 dB ごとの中央値をとる。
  測れた範囲より浅いところは 0、深いところは最後の 8 dB の傾きで伸ばす。最後に 3 点でならし、
  1 dB あたりの増え方を 0〜0.95 dB に収める (出力が入力に対して単調に増えるようにする)
- 沈み量の基準 (0 dB) は、2A / 3A は Peak Reduction 0 の書き出しのゲイン、76 はその書き出し自身の -40〜-36 dBFS のゲイン
  (3 段が 0.05 dB 以内でそろうとき)。そろわない (そこでもかかる) 深い Input では、浅い 4 本の基準を Input の一次式で伸ばす
- 2A の閾値 (Reduction 0, 5, …, 100) は、測れたものはそのまま。測れない深いもの (閾値が -38 dBFS 以下) は、
  -20 dBFS (浅ければ 0 dBFS) での沈み量を 2A の表で逆にたどって求め、浅すぎて測れないもの (0 dBFS でも 3 dB 沈まない) は、
  測れた最初の 2 点の傾きで伸ばす
"""

import json
import sys

import numpy as np

FIRST_DB, LAST_DB = -16, 60
TARGET = 3.0
MAX_SLOPE = 0.95  # 1 dB あたりの沈み量の増え方の上限 (比にして 20:1)


def steps(analysis, name):
    pts = analysis[name]["sections"]["level_steps_1k"]["points"]
    return np.array([p["in_dbfs"] for p in pts], float), np.array([p["gain_db"] for p in pts], float)


def cross(levels, gr):
    for i in range(len(gr) - 1):
        if gr[i] < TARGET <= gr[i + 1]:
            return levels[i] + (TARGET - gr[i]) / (gr[i + 1] - gr[i]) * (levels[i + 1] - levels[i])
    return None


def build(entries):
    pts = np.array([(lv - t, g) for levels, gr, t in entries for lv, g in zip(levels, gr)])
    ds = np.arange(FIRST_DB, LAST_DB + 1)
    out = np.array([np.median(pts[np.abs(pts[:, 0] - d) < 0.75, 1]) if (np.abs(pts[:, 0] - d) < 0.75).any() else np.nan for d in ds])
    good = np.where(~np.isnan(out))[0]
    out[: good[0]] = 0.0
    inner = np.arange(good[0], good[-1] + 1)
    out[inner] = np.interp(inner, good, out[good])
    last = good[-1]
    slope = (out[last] - out[last - 8]) / 8
    for i in range(last + 1, len(out)):
        out[i] = out[last] + slope * (i - last)
    # 奇数と偶数の dB の点は別の書き出しから来るので、中央値は 1 dB ごとにジグザグになる (傾きが 1 を超える段ができる)。
    # 傾きが 1 を超えると、入力を上げると出力が下がり、フィードバック型の表 (GainCurve::feedbackForm) が作れない。
    # 3 点でならして (2 dB 周期のジグザグはちょうど消える) から、1 dB あたりの増え方を 0〜MAX_SLOPE に収める
    smooth = out.copy()
    smooth[1:-1] = 0.25 * out[:-2] + 0.5 * out[1:-1] + 0.25 * out[2:]
    steps_ = np.clip(np.diff(np.clip(smooth, 0, None)), 0.0, MAX_SLOPE)
    return np.concatenate([[max(smooth[0], 0.0)], max(smooth[0], 0.0) + np.cumsum(steps_)])


def optical(a, prefix, values):
    levels, g0 = steps(a, f"{prefix}0")
    entries, thresholds = [], {}
    for v in values:
        _, g = steps(a, f"{prefix}{v}")
        gr = g0 - g
        t = cross(levels, gr)
        thresholds[v] = (t, gr)
        if t is not None and t > -38:
            entries.append((levels, gr, t))
    return build(entries), thresholds, levels


def fet(a, name):
    ins = range(54, 5, -3)
    bases = {}
    for k in ins:
        _, g = steps(a, f"sw76_{name}_in{k}")
        if abs(g[0] - g[1]) < 0.05 and abs(g[1] - g[2]) < 0.05:
            bases[k] = g[0]
    fitk = [k for k in sorted(bases) if k <= 30][:4]
    slope, icpt = np.polyfit(fitk, [bases[k] for k in fitk], 1)
    entries = []
    for k in ins:
        levels, g = steps(a, f"sw76_{name}_in{k}")
        gr = bases.get(k, slope * k + icpt) - g
        t = cross(levels, gr)
        if t is not None and t > -38:
            entries.append((levels, gr, t))
    return build(entries)


def threshold_2a(shape, thresholds, levels):
    ds = np.arange(FIRST_DB, LAST_DB + 1)

    def back(gr, at):
        for i in range(len(shape) - 1):
            if shape[i] < gr <= shape[i + 1]:
                return at - (ds[i] + (gr - shape[i]) / (shape[i + 1] - shape[i]))
        return None

    out = {}
    for r, (t, gr) in thresholds.items():
        if t is None or t < -38:
            i = int(np.where(levels == -20)[0][0])
            t = back(gr[i], levels[i]) if gr[i] > 0.3 else (back(gr[-1], levels[-1]) if gr[-1] > 0.3 else None)
        out[r] = t
    known = [r for r in sorted(out) if out[r] is not None]
    r0, r1 = known[0], known[1]
    step = (out[r1] - out[r0]) / (r1 - r0)
    for r in out:
        if out[r] is None:
            out[r] = out[r0] + step * (r - r0)
    return [out[r] for r in sorted(out)]


def array(name, values, size):
    rows = [", ".join(f"{v:.2f}f" for v in values[i : i + 10]) for i in range(0, len(values), 10)]
    return f"inline constexpr std::array<float, {size}> {name}{{\n        " + ",\n        ".join(rows) + "};\n"


def main():
    a = json.loads(open(sys.argv[1], encoding="utf-8").read())
    c2a, t2a, levels = optical(a, "sw2a_pr", range(0, 101, 5))
    c3a, _, _ = optical(a, "sw3a_pr", range(0, 101, 5))
    c76, c76all = fet(a, "r4"), fet(a, "all")
    n = LAST_DB - FIRST_DB + 1
    print(f"""#pragma once

// このファイルは plugins/shime-comp/tools/make_curves.py が書き出す。手で書き換えない (#36)。
// Waves CLA-2A / CLA-3A / CLA-76 (Bluey、Attack 3・Release 4) に 1 kHz の正弦波の階段 (-40〜0 dBFS、2 dB 刻み) を通して
// 測った値から作る。書き出しの設定は tools/sweep.json、手順は tools/README.md

#include <array>

namespace shime::dsp::data
{{

/** 表の横軸 (閾値からの距離 dB) の最初の値と刻み。1 dB 刻みで {n} 点 */
inline constexpr float curveFirstDb = {FIRST_DB:.1f}f;
inline constexpr int curvePoints = {n};

/**
    モードごとの、閾値からの距離 (dB) に対する沈み量 (GR、dB)。閾値は、沈み量が 3 dB になる入力の大きさ。
    2A・3A は Peak Reduction を、76 は Input を変えた書き出しを、閾値をそろえて重ねた中央値。
    測れた範囲より深いところは、最後の 8 dB の傾きで伸ばした。3 点でならし、1 dB あたりの増え方を 0.95 dB までにした
*/
{array("curve2A", c2a, "curvePoints")}{array("curve3A", c3a, "curvePoints")}{array("curve76", c76, "curvePoints")}{array("curve76All", c76all, "curvePoints")}
/**
    Reduction (0, 5, ..., 100) に対する閾値 (dBFS、1 kHz の正弦波のピーク)。CLA-2A の Peak Reduction と同じ目盛り。
    測れない深いところは沈み量から逆算し、浅すぎて測れないところ (CLA-2A は 0 dBFS でも 3 dB 沈まない) は、
    測れた最初の 2 点の傾きで伸ばした
*/
{array("threshold2A", threshold_2a(c2a, t2a, levels), 21)}
}} // namespace shime::dsp::data""")


if __name__ == "__main__":
    main()
