#!/usr/bin/env python3
"""書き出した音を、テスト信号と比べて数値にする。

    build/shime-comp-tools/venv/bin/python -I plugins/shime-comp/tools/analyze.py \
        --signal build/shime-comp-calibration/shime-comp-test-signal.wav \
        --timeline build/shime-comp-calibration/timeline.json \
        build/shime-comp-calibration/renders/cla2a_pr40.wav [他の render ...] [--json out.json]

測るもの (区間は make_test_signals.py の timeline.json):
  static  1 kHz の階段の各段の終わり 0.5 秒で、入力と出力の RMS から出すゲイン (dB)
  bursts  -30 dBFS の上に -6 dBFS を重ねたときの GR の動き。バーストの中の最大の GR、アタック (下地の GR から
          最大の GR までの 63% に届く時間)、バーストの終わりから、下地の GR との差が半分・1/10 に戻るまでの時間
  hold    -12 dBFS を 20 秒続けてから落としたあとの、下地の GR との差が半分・1/10 に戻るまでの時間
  thd     各正弦波の 2〜5 次の倍音の、基本波に対する大きさ (dB) と THD (%)
GR は「その時点のゲイン − 圧縮されていない -40 dBFS のときのゲイン」。プラグインの遅延は相互相関で合わせる。
下地の GR は、バースト (hold) の直前 0.2 秒の -30 dBFS でかかっている GR の平均。
"""

import argparse
import json
from pathlib import Path

import numpy as np
from pedalboard.io import AudioFile

WIN = 0.005  # GR の包絡線を測る窓 (秒)。1 kHz の 5 周期


def load(path):
    with AudioFile(str(path)) as f:
        x = f.read(f.frames)
        return x.mean(axis=0), f.samplerate


def align(x, y, sr, max_lag_sec=0.05):
    """y を x に合わせる。ドラムの区間の相互相関で遅延を求める"""
    n = len(x)
    m = int(max_lag_sec * sr)
    seg = slice(int(160 * sr), min(n, int(169 * sr)))
    a, b = x[seg], y[seg]
    best, lag = -1, 0
    for d in range(0, m):
        c = np.dot(a[: len(a) - d], b[d : len(a)])
        if c > best:
            best, lag = c, d
    y = np.concatenate([y[lag:], np.zeros(lag)])
    return y[:n], lag


def rms_db(v):
    return 20 * np.log10(np.sqrt(np.mean(v * v)) + 1e-12)


def gain_track(x, y, sr, t0, t1):
    w = int(WIN * sr)
    s, e = int(t0 * sr), int(t1 * sr)
    g = []
    for i in range(s, e - w, w):
        g.append(rms_db(y[i : i + w]) - rms_db(x[i : i + w]))
    return np.array(g)


def background_gr(gr, idx):
    """idx の直前 0.2 秒の GR の平均 (下地の -30 dBFS でかかっている GR)"""
    n = int(round(0.2 / WIN))
    return float(gr[max(0, idx - n) : idx].mean())


MIN_DEPTH_DB = 0.5  # 下地の GR よりこれだけ深くならなければ、アタック・リリースは測らない (null)


def release_times(gr, start_idx, peak, bg):
    """start_idx からあと、GR が peak から下地の GR (bg) へ、差の半分・1/10 まで戻る時間 (秒)"""
    if peak > bg - MIN_DEPTH_DB:
        return {"half": None, "tenth": None}
    out = {}
    for label, frac in (("half", 0.5), ("tenth", 0.1)):
        idx = np.where(gr[start_idx:] > bg + (peak - bg) * frac)[0]
        out[label] = round(float(idx[0]) * WIN, 4) if len(idx) else None
    return out


def analyze(x, y, sr, tl):
    """GR は、1 kHz の -40 dBFS で測ったゲインを基準にする"""
    sec = {s["name"]: s for s in tl["sections"]}
    res = {}

    s = sec["level_steps_1k"]
    levels = list(range(-40, 1, 2))
    static = []
    for i, lv in enumerate(levels):
        t1 = s["start_sec"] + (i + 1) * 1.5
        a, b = int((t1 - 0.5) * sr), int(t1 * sr)
        static.append({"in_dbfs": lv, "gain_db": round(rms_db(y[a:b]) - rms_db(x[a:b]), 2)})
    base = static[0]["gain_db"]  # -40 dBFS (圧縮されていない前提) のときのゲイン
    for p in static:
        p["gr_db"] = round(p["gain_db"] - base, 2)
    res["static"] = static
    res["base_gain_db"] = base

    s = sec["bursts_1k"]
    bursts = []
    t = s["start_sec"]
    for d in (0.05, 0.2, 1.0, 4.0):
        g = gain_track(x, y, sr, t, t + 2.0 + d + 8.0)
        gr = g - base
        # on はバーストの最初の窓、off はバーストが終わった直後の窓。浮動小数点の誤差で 1 窓ずれないよう round で出す
        on, off = int(round(2.0 / WIN)), int(round((2.0 + d) / WIN))
        bg = background_gr(gr, on)
        peak = float(gr[on:off].min())
        hit = np.where(gr[on:off] <= bg + (peak - bg) * 0.63)[0]
        attack = round(float(hit[0]) * WIN, 4) if len(hit) and peak <= bg - MIN_DEPTH_DB else None
        rel = release_times(gr, off, peak, bg)
        bursts.append({"burst_sec": d, "background_gr_db": round(bg, 2), "peak_gr_db": round(peak, 2), "attack_63_sec": attack,
                       "release_half_sec": rel["half"], "release_tenth_sec": rel["tenth"]})
        t += 2.0 + d + 8.0
    res["bursts"] = bursts

    s = sec["long_hold_1k"]
    g = gain_track(x, y, sr, s["start_sec"], s["start_sec"] + s["length_sec"])
    gr = g - base
    on, off = int(round(2.0 / WIN)), int(round(22.0 / WIN))
    bg = background_gr(gr, on)
    end = float(gr[off - 5 : off].min())  # 落とす直前 25 ms の GR
    rel = release_times(gr, off, end, bg)
    res["hold"] = {"background_gr_db": round(bg, 2), "gr_at_end_db": round(end, 2), "release_half_sec": rel["half"], "release_tenth_sec": rel["tenth"]}

    s = sec["tones"]
    thd = []
    t = s["start_sec"]
    for f in (50, 100, 200, 1000, 5000, 10000):
        for lv in (-18, -6):
            a, b = int((t + 0.5) * sr), int((t + 1.5) * sr)
            seg = y[a:b] * np.hanning(b - a)
            spec = np.abs(np.fft.rfft(seg))
            freqs = np.fft.rfftfreq(len(seg), 1 / sr)

            def mag(fr):
                i = int(round(fr / (freqs[1] - freqs[0])))
                return spec[max(0, i - 3) : i + 4].max()

            f0 = mag(f)
            hs = {f"h{k}_db": round(20 * np.log10(mag(f * k) / f0 + 1e-12), 1) for k in range(2, 6) if f * k < sr / 2}
            total = np.sqrt(sum(mag(f * k) ** 2 for k in range(2, 6) if f * k < sr / 2)) / f0
            thd.append({"freq": f, "in_dbfs": lv, "gain_db": round(rms_db(y[a:b]) - rms_db(x[a:b]), 2), "thd_pct": round(100 * total, 3), **hs})
            t += 2.5
    res["thd"] = thd
    return res


def summary(name, r):
    st = {p["in_dbfs"]: p["gr_db"] for p in r["static"]}
    b = {p["burst_sec"]: p for p in r["bursts"]}
    t1k = [p for p in r["thd"] if p["freq"] == 1000 and p["in_dbfs"] == -6][0]
    t100 = [p for p in r["thd"] if p["freq"] == 100 and p["in_dbfs"] == -6][0]
    return (f"{name:16s} GR@-20:{st[-20]:6.2f} @-10:{st[-10]:6.2f} @0:{st[0]:6.2f} | "
            f"burst1s pk {b[1.0]['peak_gr_db']:6.2f} atk {b[1.0]['attack_63_sec']} rel½ {b[1.0]['release_half_sec']} rel⅒ {b[1.0]['release_tenth_sec']} | "
            f"hold rel½ {r['hold']['release_half_sec']} rel⅒ {r['hold']['release_tenth_sec']} | "
            f"THD 1k {t1k['thd_pct']}% 100Hz {t100['thd_pct']}%")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--signal", required=True)
    ap.add_argument("--timeline", required=True)
    ap.add_argument("--json")
    ap.add_argument("renders", nargs="+")
    args = ap.parse_args()
    x, sr = load(args.signal)
    tl = json.loads(Path(args.timeline).read_text(encoding="utf-8"))
    out = {}
    for path in args.renders:
        y, _ = load(path)
        y, lag = align(x, y, sr)
        r = analyze(x, y, sr, tl)
        r["latency_samples"] = lag
        name = Path(path).stem
        out[name] = r
        print(summary(name, r), flush=True)
    if args.json:
        Path(args.json).write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
