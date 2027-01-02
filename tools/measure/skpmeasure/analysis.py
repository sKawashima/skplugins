"""書き出した音を、テスト信号と比べて数値にする。区間の種類 (timeline.json の kind) ごとに測り方を選ぶ。

GR は「その時点のゲイン − 基準のゲイン」。基準のゲインは、最初の steps 区間のいちばん小さいレベルの段で測ったゲイン
(圧縮されていない前提)。steps 区間が無ければ 0 dB を基準にする。その段でもかかる深い設定では、GR を小さめに測る。
ゲインは、窓 (既定 5 ms) ごとの入力と出力の RMS の差。アタックは窓の幅より細かく分けられない。
"""

import numpy as np
from pedalboard.io import AudioFile

WIN = 0.005  # GR の包絡線を測る窓 (秒)
MIN_DEPTH_DB = 0.5  # バーストで GR が下地よりこれだけ深くならなければ、アタック・リリースは測らない (null)
BG_SEC = 0.2  # 下地の GR を測る、バーストの直前の長さ (秒)


def load(path):
    """左右を平均したモノラルと、サンプルレート"""
    with AudioFile(str(path)) as f:
        return f.read(f.frames).mean(axis=0), f.samplerate


def rms_db(v):
    return float(20 * np.log10(np.sqrt(np.mean(v * v)) + 1e-12))


def find_section(timeline, **match):
    for s in timeline["sections"]:
        if all(s.get(k) == v or s["params"].get(k) == v for k, v in match.items()):
            return s
    return None


def align(x, y, sr, timeline, max_lag_sec=0.05):
    """y を x に合わせる。align=True の区間の相互相関の絶対値の最大で、プラグインの遅延 (サンプル) と極性 (1 / -1) を求める"""
    s = find_section(timeline, align=True)
    if s is None:
        raise SystemExit("ERROR: timeline.json に遅延を合わせる区間 (align=True) が無い")
    a0, a1 = int(s["start_sec"] * sr), int((s["start_sec"] + s["length_sec"]) * sr)
    a, b = x[a0:a1], y[a0:a1 + int(max_lag_sec * sr)]
    n = 1 << int(np.ceil(np.log2(len(a) + len(b))))
    c = np.fft.irfft(np.fft.rfft(b, n) * np.conj(np.fft.rfft(a, n)), n)  # c[d] = Σ a[i]·b[i+d]
    c = c[: int(max_lag_sec * sr)]
    lag = int(np.argmax(np.abs(c)))  # 極性が反転する出力でも遅延を取り違えない
    polarity = 1 if c[lag] >= 0 else -1
    y = np.concatenate([y[lag:], np.zeros(lag)])
    return y[: len(x)], lag, polarity


def gain_track(x, y, sr, t0, t1, win=WIN):
    """t0〜t1 秒を win 秒の窓に分け、窓ごとのゲイン (dB) を並べる"""
    w = int(round(win * sr))
    s, e = int(round(t0 * sr)), int(round(t1 * sr))
    n = (e - s) // w
    xs = x[s : s + n * w].reshape(n, w)
    ys = y[s : s + n * w].reshape(n, w)
    return 20 * np.log10(np.sqrt((ys * ys).mean(axis=1)) + 1e-12) - 20 * np.log10(np.sqrt((xs * xs).mean(axis=1)) + 1e-12)


def analyze_steps(x, y, sr, s, measure_sec=0.5):
    """各段の終わり measure_sec 秒の入出力の RMS からゲインを出す"""
    p = s["params"]
    m = min(measure_sec, p["step_sec"] / 2)
    pts = []
    for i, lv in enumerate(p["levels"]):
        t1 = s["start_sec"] + (i + 1) * p["step_sec"]
        a, b = int((t1 - m) * sr), int(t1 * sr)
        pts.append({"in_dbfs": lv, "gain_db": round(rms_db(y[a:b]) - rms_db(x[a:b]), 2)})
    return {"kind": "steps", "points": pts}


def release_times(gr, start, peak, bg, win=WIN):
    """start の窓からあと、GR が peak から下地の GR (bg) へ、差の半分・1/10 まで戻る時間 (秒)"""
    if peak > bg - MIN_DEPTH_DB:
        return None, None
    out = []
    for frac in (0.5, 0.1):
        idx = np.where(gr[start:] > bg + (peak - bg) * frac)[0]
        out.append(round(float(idx[0]) * win, 4) if len(idx) else None)
    return tuple(out)


def analyze_bursts(x, y, sr, s, base, win=WIN):
    """バーストごとに、下地の GR・バーストの中の最大の GR・アタック (下地から最大までの 63% に届く時間)・
    バーストの終わりから下地との差が半分・1/10 に戻る時間と、GR の包絡線"""
    p = s["params"]
    t = s["start_sec"]
    res = []
    for d in p["durations"]:
        block = p["lead_sec"] + d + p["tail_sec"]
        gr = gain_track(x, y, sr, t, t + block, win) - base
        on, off = int(round(p["lead_sec"] / win)), int(round((p["lead_sec"] + d) / win))  # バーストの最初の窓 / 終わった直後の窓
        bg = float(gr[max(0, on - int(round(BG_SEC / win))) : on].mean())
        peak = float(gr[on:off].min())
        attack = None
        if peak <= bg - MIN_DEPTH_DB:
            hit = np.where(gr[on:off] <= bg + (peak - bg) * 0.63)[0]
            attack = round(float(hit[0]) * win, 4) if len(hit) else None
        half, tenth = release_times(gr, off, peak, bg, win)
        res.append({"burst_sec": d, "background_gr_db": round(bg, 2), "peak_gr_db": round(peak, 2), "attack_63_sec": attack,
                    "release_half_sec": half, "release_tenth_sec": tenth,
                    "envelope": {"dt_sec": win, "burst_start_sec": p["lead_sec"], "gr_db": [round(float(v), 2) for v in gr]}})
        t += block
    return {"kind": "bursts", "bursts": res}


def analyze_tones(x, y, sr, s):
    """各正弦波の真ん中の半分で、2〜5 次の倍音の大きさ (基本波に対する dB) と THD (%)、ゲイン"""
    p = s["params"]
    res = []
    t = s["start_sec"]
    for f in p["freqs"]:
        for lv in p["levels"]:
            a, b = int((t + p["tone_sec"] * 0.25) * sr), int((t + p["tone_sec"] * 0.75) * sr)
            spec = np.abs(np.fft.rfft(y[a:b] * np.hanning(b - a)))
            df = sr / (b - a)

            def mag(fr):
                i = int(round(fr / df))
                return spec[max(0, i - 3) : i + 4].max()

            f0 = mag(f)
            ks = [k for k in range(2, 6) if f * k < sr / 2] if f0 > 1e-9 else []  # 基本波が出ていなければ倍音は測らない (null)
            hs = {f"h{k}_db": round(float(20 * np.log10(mag(f * k) / f0 + 1e-12)), 1) for k in ks}
            thd = float(np.sqrt(sum(mag(f * k) ** 2 for k in ks)) / f0) if ks else None
            res.append({"freq": f, "in_dbfs": lv, "gain_db": round(rms_db(y[a:b]) - rms_db(x[a:b]), 2),
                        "thd_pct": round(100 * thd, 3) if thd is not None else None, **hs})
            t += p["tone_sec"] + p["gap_sec"]
    return {"kind": "tones", "tones": res}


def third_octave_centers(lo=25.0, hi=16000.0):
    k = np.arange(np.ceil(3 * np.log2(lo / 1000)), np.floor(3 * np.log2(hi / 1000)) + 1)
    return 1000 * 2 ** (k / 3)


def analyze_noise(x, y, sr, s, nfft=16384, skip_sec=1.0):
    """1/3 オクターブの帯域ごとに、出力と入力のパワーの比 (dB)。最初の skip_sec 秒は飛ばす"""
    a, b = int((s["start_sec"] + skip_sec) * sr), int((s["start_sec"] + s["length_sec"]) * sr)
    if b - a <= nfft:
        raise SystemExit(f"ERROR: noise の区間 {s['name']} が短すぎる ({skip_sec + nfft / sr:.2f} 秒より長くする)")
    win = np.hanning(nfft)
    px = py = 0
    for i in range(a, b - nfft, nfft // 2):
        px = px + np.abs(np.fft.rfft(x[i : i + nfft] * win)) ** 2
        py = py + np.abs(np.fft.rfft(y[i : i + nfft] * win)) ** 2
    freqs = np.fft.rfftfreq(nfft, 1 / sr)
    bands = []
    for fc in third_octave_centers(hi=min(16000.0, sr / 2 / 1.2)):
        m = (freqs >= fc / 2 ** (1 / 6)) & (freqs < fc * 2 ** (1 / 6))
        if m.any():
            bands.append({"hz": round(float(fc), 1), "gain_db": round(float(10 * np.log10(py[m].sum() / (px[m].sum() + 1e-30) + 1e-30)), 2)})
    return {"kind": "noise", "gain_db": round(rms_db(y[a:b]) - rms_db(x[a:b]), 2), "bands": bands}


def analyze_music(x, y, sr, s):
    """素材の区間の、入出力の RMS・ピーク・クレストファクター (ピーク − RMS)"""
    a, b = int(s["start_sec"] * sr), int((s["start_sec"] + s["length_sec"]) * sr)

    def pk(v):
        return float(20 * np.log10(np.max(np.abs(v)) + 1e-12))

    xi, yo = x[a:b], y[a:b]
    return {"kind": "music", "gain_db": round(rms_db(yo) - rms_db(xi), 2), "in_rms_dbfs": round(rms_db(xi), 2), "out_rms_dbfs": round(rms_db(yo), 2),
            "in_peak_dbfs": round(pk(xi), 2), "out_peak_dbfs": round(pk(yo), 2),
            "in_crest_db": round(pk(xi) - rms_db(xi), 2), "out_crest_db": round(pk(yo) - rms_db(yo), 2)}


ANALYZERS = {"steps": analyze_steps, "tones": analyze_tones, "noise": analyze_noise, "music": analyze_music}


def analyze(x, y, sr, timeline):
    if sr != timeline["sample_rate"]:
        raise SystemExit(f"ERROR: サンプルレートが timeline.json ({timeline['sample_rate']}) と違う ({sr})")
    y, lag, polarity = align(x, y, sr, timeline)
    steps = find_section(timeline, kind="steps")
    base = 0.0
    if steps:
        base = analyze_steps(x, y, sr, steps)["points"][int(np.argmin(steps["params"]["levels"]))]["gain_db"]
    out = {"latency_samples": lag, "polarity": polarity, "base_gain_db": base, "base_from": steps["name"] if steps else None, "sections": {}}
    for s in timeline["sections"]:
        if s["kind"] == "bursts":
            r = analyze_bursts(x, y, sr, s, base)
        else:
            r = ANALYZERS[s["kind"]](x, y, sr, s)
        if s["kind"] == "steps":
            for p in r["points"]:
                p["gr_db"] = round(p["gain_db"] - base, 2)
        out["sections"][s["name"]] = r
    return out


def summary(name, r):
    """1 行の要約 (画面用)"""
    parts = [f"{name:20s} latency {r['latency_samples']:4d}" + (" (極性反転)" if r["polarity"] < 0 else "")]
    for sname, s in r["sections"].items():
        if s["kind"] == "steps":
            top = s["points"][-1]
            parts.append(f"{sname}: GR@{top['in_dbfs']} {top['gr_db']:.2f}")
        elif s["kind"] == "bursts":
            b = max(s["bursts"], key=lambda v: v["burst_sec"])
            parts.append(f"{sname}[{b['burst_sec']}s]: pk {b['peak_gr_db']:.2f} atk {b['attack_63_sec']} rel½ {b['release_half_sec']}")
        elif s["kind"] == "noise":
            parts.append(f"{sname}: gain {s['gain_db']:.2f}")
    return " | ".join(parts)
