#!/usr/bin/env python3
"""SHIME Comp の 1 つのモードの時定数と音色を、CLA の書き出しに合わせる (#36)。

シミュレーター (tests/simulate.cpp。プラグインと同じ src/core の処理) にテスト信号を通し、
tools/measure と同じ物差しで CLA の掃引の書き出しと比べて、ずれが小さくなる値を Nelder-Mead で探す。

    build/measure/venv/bin/python -I plugins/shime-comp/tools/fit.py \
        --sim build/check/plugins/shime-comp/tests/shime_comp_simulate \
        --timeline build/measure/shime-comp/timeline.json --renders build/measure/shime-comp/sweep \
        --mode 0 --targets sw2a_pr50:-17.28,sw2a_pr60:-23.46,sw2a_pr70:-29.59 \
        --fit attack,fastRelease,slowShare [--tones] 名前=値 ...

--targets は「書き出しの名前:閾値 (dBFS)」の並び。閾値は、その書き出しで 1 kHz の正弦波が 3 dB 沈む大きさ。
--fit に並べた名前を動かし、それ以外の 名前=値 は固定する (名前は simulate.cpp の先頭)。
--tones を付けると、正弦波の区間の周波数ごとのゲインと倍音も比べる (サイドチェーンのフィルター・音色を合わせるとき)。
scipy が要る (tools/measure の requirements.txt には入れていない。`build/measure/venv/bin/pip install scipy`)
"""

import argparse
import importlib.util
import json
import subprocess
from pathlib import Path

import numpy as np
from scipy.optimize import minimize

ROOT = Path(__file__).resolve().parents[3]
_spec = importlib.util.spec_from_file_location("analysis", ROOT / "tools/measure/skpmeasure/analysis.py")
an = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(an)

# 対数で動かさない (0 や負をとりうる) 値
LINEAR = {"slowShare", "scGain", "h2", "shelfGain", "delay"}
# 0 か 1 の切り替え (simulate.cpp は 0.5 で分ける)。連続の値として探しても意味がないので、--fit には入れず 名前=0/1 で決める
SWITCHES = {"dbDomain", "feedback"}
# 0 以上の値 (LINEAR のうち、マイナスにならないもの)
NON_NEGATIVE = {"slowShare", "h2", "delay"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", required=True)
    ap.add_argument("--timeline", required=True, help="measure.py signal --preset dynamics が作った timeline.json")
    ap.add_argument("--renders", required=True, help="sweep.json の書き出しのフォルダ")
    ap.add_argument("--mode", type=int, required=True)
    ap.add_argument("--targets", required=True)
    ap.add_argument("--fit", required=True)
    ap.add_argument("--tones", action="store_true")
    ap.add_argument("--evals", type=int, default=80, help="動かす値 1 つあたりの評価の回数")
    ap.add_argument("params", nargs="*")
    args = ap.parse_args()

    tl_path = Path(args.timeline)
    tl = json.loads(tl_path.read_text(encoding="utf-8"))
    x, sr = an.load(tl_path.parent / tl["signal"])
    # ピンクノイズから後ろは比べないので、正弦波の区間の終わりで切る
    tones = an.find_section(tl, name="tones")
    end = int((tones["start_sec"] + tones["length_sec"] + 0.5) * sr)
    x_full = x
    x = x[:end]
    short = dict(tl, sections=[s for s in tl["sections"] if s["start_sec"] < end / sr])
    raw = np.repeat(x.astype(np.float32), 2).tobytes()

    def simulate(threshold, params):
        cmd = [args.sim, "voice", str(args.mode), str(threshold)] + [f"{k}={v}" for k, v in params.items()]
        out = subprocess.run(cmd, input=raw, capture_output=True, check=True, env={"SHIME_FS": str(sr)}).stdout
        return np.frombuffer(out, dtype=np.float32)[::2].astype(np.float64)

    bursts = an.find_section(tl, name="bursts_1k")
    bp = bursts["params"]
    onset = bursts["start_sec"]  # 1 秒のバーストの始まり
    for d in bp["durations"]:
        if d == 1.0:
            onset += bp["lead_sec"]
            break
        onset += bp["lead_sec"] + d + bp["tail_sec"]

    def attack_curve(y):
        """1 秒のバーストの始まりから 60 ms の、1 ms ごとのゲイン (analysis の窓は 5 ms なので、アタックだけ細かく見る)"""
        return an.gain_track(x, y, sr, onset, onset + 0.06, win=0.001)

    def metrics(y):
        r = {"base": 0.0}
        steps = an.analyze_steps(x, y, sr, an.find_section(short, kind="steps"))["points"]
        r["base"] = steps[0]["gain_db"]  # -40 dBFS (いちばん小さい段)
        r["static"] = [p["gain_db"] - r["base"] for p in steps]
        r["bursts"] = an.analyze_bursts(x, y, sr, bursts, r["base"])["bursts"]
        r["hold"] = an.analyze_bursts(x, y, sr, an.find_section(short, name="long_hold_1k"), r["base"])["bursts"][0]
        r["tones"] = an.analyze_tones(x, y, sr, tones)["tones"]
        r["attack_curve"] = attack_curve(y) - r["base"]
        return r

    def tlog(a, b):
        if a is None and b is None:
            return 0.0
        if a is None or b is None:
            return 4.0
        return (10 * np.log10((a + 0.01) / (b + 0.01))) ** 2

    def loss(ms, mc):
        total = sum((a - b) ** 2 for a, b in zip(ms["static"], mc["static"])) / len(ms["static"]) * 3
        for a, b in zip(ms["bursts"], mc["bursts"]):
            total += (a["peak_gr_db"] - b["peak_gr_db"]) ** 2 * 0.5
            total += tlog(a["release_half_sec"], b["release_half_sec"]) + tlog(a["release_tenth_sec"], b["release_tenth_sec"])
        total += tlog(ms["hold"]["release_half_sec"], mc["hold"]["release_half_sec"])
        total += tlog(ms["hold"]["release_tenth_sec"], mc["hold"]["release_tenth_sec"])
        total += np.mean((ms["attack_curve"] - mc["attack_curve"]) ** 2) * 2
        if args.tones:
            for a, b in zip(ms["tones"], mc["tones"]):
                total += ((a["gain_db"] - ms["base"]) - (b["gain_db"] - mc["base"])) ** 2 * 0.5
                for h in ("h2_db", "h3_db"):
                    if a.get(h) is not None and b.get(h) is not None and b[h] > -80:
                        total += ((max(a[h], -90) - b[h]) / 6) ** 2 * 0.3
        return total

    fixed = {k: float(v) for k, v in (p.split("=") for p in args.params)}
    keys = args.fit.split(",")
    if bad := [k for k in keys if k in SWITCHES]:
        raise SystemExit(f"ERROR: {', '.join(bad)} は 0 / 1 の切り替えなので --fit に入れられない。名前=0 か 名前=1 で決める")
    if bad := [k for k in keys if k not in LINEAR and fixed.get(k, 0.0) <= 0.0]:
        raise SystemExit(f"ERROR: {', '.join(bad)} は対数で探すので、始めの値を 0 より大きくする (名前=値)")
    refs = []
    for item in args.targets.split(","):
        name, threshold = item.split(":")
        y, _ = an.load(Path(args.renders) / f"{name}.wav")
        y, _, _ = an.align(x_full, y, sr, tl)
        y = y[:end]
        refs.append((float(threshold), metrics(y)))

    def decode(v):
        p = dict(fixed)
        for k, val in zip(keys, v):
            p[k] = float(val) if k in LINEAR else float(np.exp(val))
        return p

    best = {"loss": float("inf"), "params": None}

    def objective(v):
        p = decode(v)
        if not 0.0 <= p.get("slowShare", 0.5) <= 1.0 or any(p.get(k, 0.0) < 0.0 for k in NON_NEGATIVE):
            return 1e6
        total = sum(loss(metrics(simulate(t, p)), mc) for t, mc in refs)
        if total < best["loss"]:
            best.update(loss=total, params=p)
            print(round(total, 3), {k: round(p[k], 5) for k in keys}, flush=True)
        return total

    x0 = [fixed[k] if k in LINEAR else np.log(fixed[k]) for k in keys]
    minimize(objective, x0, method="Nelder-Mead", options={"maxfev": len(keys) * args.evals, "xatol": 1e-3, "fatol": 1e-3})
    print("BEST", json.dumps(best["params"]))


if __name__ == "__main__":
    main()
