"""テスト信号の部品。区間を順に足して、WAV と区間の時刻 (timeline.json) を書く。

区間には種類 (kind) とパラメータを残す。analysis.py は kind を見て、区間ごとの測り方を選ぶ。

    from skpmeasure import presets
    from skpmeasure.signals import SignalBuilder
    b = SignalBuilder()
    presets.dynamics(b)          # 決まった並びを使う
    b.tones("hf_tones", freqs=[8000, 12000], levels=[-12])  # 区間を足す
    b.write(outdir)
"""

import json
import math
import wave
from pathlib import Path

import numpy as np

SR = 48000


def db(x):
    return 10.0 ** (x / 20.0)


def _fade(n, sr, fade):
    g = np.ones(n)
    nf = min(int(fade * sr), n // 2)
    if nf > 0:
        ramp = np.arange(nf) / nf
        g[:nf] = ramp
        g[n - nf :] = ramp[::-1]
    return g


def sine(freq, dbfs, seconds, sr=SR, fade=0.005):
    """両端を fade 秒でなめらかにした正弦波"""
    n = int(round(seconds * sr))
    t = np.arange(n) / sr
    return db(dbfs) * _fade(n, sr, fade) * np.sin(2 * np.pi * freq * t)


def silence(seconds, sr=SR):
    return np.zeros(int(round(seconds * sr)))


def level_segments(freq, segments, sr=SR):
    """正弦波を [(レベル dBFS, 秒), ...] の順にレベルを変えて鳴らす。位相はつなげる (境でクリックを出さない)"""
    amp = np.concatenate([np.full(int(round(sec * sr)), db(lv)) for lv, sec in segments])
    return amp * np.sin(2 * np.pi * freq * np.arange(len(amp)) / sr)


def level_steps(freq, levels, seconds, sr=SR):
    """正弦波のレベルを、同じ長さの段で階段状に変える"""
    return level_segments(freq, [(lv, seconds) for lv in levels], sr)


def pink_noise(dbfs_rms, seconds, sr=SR, seed=1):
    """Paul Kellet の近似フィルターで作るピンクノイズ。RMS を dbfs_rms に合わせる"""
    rnd = np.random.default_rng(seed)
    w = rnd.uniform(-1, 1, int(round(seconds * sr)))
    b = [0.0] * 7
    out = np.empty_like(w)
    for i, v in enumerate(w):
        b[0] = 0.99886 * b[0] + v * 0.0555179
        b[1] = 0.99332 * b[1] + v * 0.0750759
        b[2] = 0.96900 * b[2] + v * 0.1538520
        b[3] = 0.86650 * b[3] + v * 0.3104856
        b[4] = 0.55000 * b[4] + v * 0.5329522
        b[5] = -0.7616 * b[5] - v * 0.0168980
        out[i] = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + v * 0.5362
        b[6] = v * 0.115926
    return out * (db(dbfs_rms) / np.sqrt(np.mean(out * out)))


def drum_loop(bars=4, bpm=100.0, peak_dbfs=-6.0, sr=SR, seed=2):
    """合成のキック・スネア・ハイハット (著作物を含まない素材)"""
    rnd = np.random.default_rng(seed)
    beat = 60.0 / bpm
    out = np.zeros(int(bars * 4 * beat * sr))

    def add(start, x):
        s = int(start * sr)
        e = min(len(out), s + len(x))
        out[s:e] += x[: e - s]

    t = np.arange(int(0.35 * sr)) / sr
    kick = 0.9 * np.exp(-t * 9) * np.sin(np.cumsum(2 * np.pi * (45 + 110 * np.exp(-t * 30)) / sr))
    for bar in range(bars):
        t0 = bar * 4 * beat
        for k in (0, 2.5):
            add(t0 + k * beat, kick)
        for s in (1, 3):
            ts = np.arange(int(0.25 * sr)) / sr
            add(t0 + s * beat, 0.45 * np.exp(-ts * 18) * np.sin(2 * np.pi * 190 * ts) + 0.35 * np.exp(-ts * 14) * rnd.uniform(-1, 1, len(ts)))
        for h in range(8):
            th = np.arange(int(0.06 * sr)) / sr
            add(t0 + h * beat / 2, 0.12 * np.exp(-th * 70) * rnd.uniform(-1, 1, len(th)))
    return out * (db(peak_dbfs) / np.max(np.abs(out)))


def bass_line(bars=4, bpm=100.0, peak_dbfs=-6.0, sr=SR):
    """合成のベース (ノコギリ波を丸めた音)。1 小節に 4 音 (E1 E1 A1 G1)"""
    beat = 60.0 / bpm
    t = np.arange(int(beat * sr)) / sr
    env = np.minimum(1.0, t / 0.005) * np.exp(-t * 1.5)
    notes = [41.2, 41.2, 55.0, 49.0] * bars
    out = np.concatenate([env * sum(np.sin(2 * np.pi * f * k * t) / k for k in range(1, 8)) for f in notes])
    return out * (db(peak_dbfs) / np.max(np.abs(out)))


class SignalBuilder:
    """区間を順に足していく。区間のあいだには gap 秒の無音を入れる"""

    def __init__(self, sr=SR, gap=1.0):
        self.sr = sr
        self.gap = gap
        self.parts = [silence(gap, sr)]
        self.length = len(self.parts[0])
        self.sections = []

    def silence(self, seconds):
        """区間の前に無音を足す (前の区間の影響が消えてから測りたいとき)"""
        self._append(silence(seconds, self.sr))
        return self

    def _append(self, x):
        self.parts.append(x)
        self.length += len(x)

    def section(self, name, kind, purpose, samples, **params):
        if any(s["name"] == name for s in self.sections):
            raise ValueError(f"区間の名前が重なっている: {name}")
        self.sections.append({"name": name, "kind": kind, "start_sec": round(self.length / self.sr, 6),
                              "length_sec": round(len(samples) / self.sr, 6), "purpose": purpose, "params": params})
        self._append(samples)
        self._append(silence(self.gap, self.sr))
        return self

    def steps(self, name, freq=1000, levels=range(-40, 1, 2), step_sec=1.5, purpose="正弦波のレベルを階段状に上げる。各段の終わりで静的なかかり方 (入出力の曲線) を測る"):
        levels = list(levels)
        return self.section(name, "steps", purpose, level_steps(freq, levels, step_sec, self.sr), freq=freq, levels=levels, step_sec=step_sec)

    def bursts(self, name, freq=1000, base_dbfs=-30, burst_dbfs=-6, durations=(0.05, 0.2, 1.0, 4.0), lead_sec=2.0, tail_sec=8.0,
               purpose="下地のレベルの上に、大きい音を決まった長さだけ重ねる。アタックとリリース、直前の圧縮の長さで戻りが変わるかを測る"):
        durations = list(durations)
        segs = []
        for d in durations:  # 1 つのバーストは、下地 lead_sec → 大きい音 d → 下地 tail_sec
            segs += [(base_dbfs, lead_sec), (burst_dbfs, d), (base_dbfs, tail_sec)]
        x = level_segments(freq, segs, self.sr)
        return self.section(name, "bursts", purpose, x, freq=freq, base_dbfs=base_dbfs, burst_dbfs=burst_dbfs, durations=durations, lead_sec=lead_sec, tail_sec=tail_sec)

    def tones(self, name, freqs=(50, 100, 200, 1000, 5000, 10000), levels=(-18, -6), tone_sec=2.0, gap_sec=0.5,
              purpose="正弦波を周波数とレベルを変えて鳴らす。倍音 (THD) と、周波数によるゲインの違いを測る"):
        freqs, levels = list(freqs), list(levels)
        x = np.concatenate([np.concatenate([sine(f, lv, tone_sec, self.sr), silence(gap_sec, self.sr)]) for f in freqs for lv in levels])
        return self.section(name, "tones", purpose, x, freqs=freqs, levels=levels, tone_sec=tone_sec, gap_sec=gap_sec)

    def noise(self, name, dbfs_rms=-18, seconds=10.0, purpose="ピンクノイズ。広い帯域でのかかり方と、周波数特性 (1/3 オクターブ) を測る"):
        return self.section(name, "noise", purpose, pink_noise(dbfs_rms, seconds, self.sr), dbfs_rms=dbfs_rms)

    def music(self, name, source="drums", align=False, purpose=None, **kw):
        """合成の素材 (drums / bass)。align=True の区間で、解析のときにプラグインの遅延を合わせる"""
        gen = {"drums": drum_loop, "bass": bass_line}[source]
        text = purpose or {"drums": "合成のドラム。トランジェントへの反応を聴き比べる", "bass": "合成のベース。低域の歪みとリリースを聴き比べる"}[source]
        return self.section(name, "music", text, gen(sr=self.sr, **kw), source=source, align=align)

    def write(self, outdir, stem="test-signal"):
        """<stem>.wav (24 bit・ステレオ、左右同じ) と timeline.json を書く"""
        outdir = Path(outdir)
        outdir.mkdir(parents=True, exist_ok=True)
        x = np.concatenate(self.parts)
        peak = float(np.max(np.abs(x)))
        if peak > 1.0:
            raise ValueError(f"0 dBFS を超える区間がある (ピーク {20 * math.log10(peak):.2f} dBFS)")
        if not any(s["params"].get("align") for s in self.sections):
            raise ValueError("遅延を合わせる区間 (music(..., align=True)) が無い")
        v = np.clip(np.round(x * 8388607), -8388608, 8388607).astype("<i4")
        b = v.view(np.uint8).reshape(-1, 4)[:, :3]
        frames = np.concatenate([b, b], axis=1).tobytes()
        wav = outdir / f"{stem}.wav"
        with wave.open(str(wav), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(3)
            w.setframerate(self.sr)
            w.writeframes(frames)
        meta = {"sample_rate": self.sr, "bit_depth": 24, "channels": 2, "total_sec": round(len(x) / self.sr, 3), "signal": wav.name,
                "sections": self.sections}
        (outdir / "timeline.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
        return wav
