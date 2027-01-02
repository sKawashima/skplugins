#!/usr/bin/env python3
"""SHIME Comp を Waves CLA-2A / CLA-3A / CLA-76 に合わせるためのテスト信号を作る。

標準ライブラリだけで、48 kHz・24 bit・ステレオ (左右同じ) の WAV と、
各区間の開始時刻を書いた JSON を出力する。

    python3 plugins/shime-comp/tools/make_test_signals.py <出力フォルダ>

区間の中身と、それぞれで何を測るかは timeline.json の "purpose" に書く。
"""

import json
import math
import random
import struct
import sys
import wave
from pathlib import Path

SR = 48000
SILENCE = 1.0  # 区間の間の無音 (秒)
SETTLE = 10.0  # バースト・hold の区間の前に置く無音 (秒)。前の区間の圧縮から戻りきってから測る


def db(x):
    return 10.0 ** (x / 20.0)


def sine(freq, dbfs, seconds, fade=0.005):
    n = int(seconds * SR)
    amp = db(dbfs)
    nf = int(fade * SR)
    out = []
    for i in range(n):
        g = 1.0
        if i < nf:
            g = i / nf
        elif i > n - nf:
            g = (n - i) / nf
        out.append(amp * g * math.sin(2 * math.pi * freq * i / SR))
    return out


def silence(seconds):
    return [0.0] * int(seconds * SR)


def level_steps(freq, levels, seconds):
    """レベルを階段状に変える。位相はつなげる (段の境でクリックを出さない)"""
    out = []
    phase = 0.0
    step = 2 * math.pi * freq / SR
    for lv in levels:
        amp = db(lv)
        for _ in range(int(seconds * SR)):
            out.append(amp * math.sin(phase))
            phase += step
    return out


def pink_noise(dbfs_rms, seconds, seed=1):
    """Paul Kellet の近似フィルターで作るピンクノイズ。RMS を合わせる"""
    rnd = random.Random(seed)
    b = [0.0] * 7
    raw = []
    for _ in range(int(seconds * SR)):
        w = rnd.uniform(-1, 1)
        b[0] = 0.99886 * b[0] + w * 0.0555179
        b[1] = 0.99332 * b[1] + w * 0.0750759
        b[2] = 0.96900 * b[2] + w * 0.1538520
        b[3] = 0.86650 * b[3] + w * 0.3104856
        b[4] = 0.55000 * b[4] + w * 0.5329522
        b[5] = -0.7616 * b[5] - w * 0.0168980
        raw.append(b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362)
        b[6] = w * 0.115926
    rms = math.sqrt(sum(x * x for x in raw) / len(raw))
    g = db(dbfs_rms) / rms
    return [x * g for x in raw]


def drum_loop(bars=4, bpm=100.0, seed=2):
    """合成のキック・スネア・ハイハット (著作物を含まない素材)"""
    rnd = random.Random(seed)
    beat = 60.0 / bpm
    n = int(bars * 4 * beat * SR)
    out = [0.0] * n

    def add(start, samples):
        s = int(start * SR)
        for i, v in enumerate(samples):
            if s + i < n:
                out[s + i] += v

    def kick():
        m = int(0.35 * SR)
        res, ph = [], 0.0
        for i in range(m):
            t = i / SR
            f = 45 + 110 * math.exp(-t * 30)
            ph += 2 * math.pi * f / SR
            res.append(0.9 * math.exp(-t * 9) * math.sin(ph))
        return res

    def snare():
        m = int(0.25 * SR)
        return [
            0.45 * math.exp(-(i / SR) * 18) * math.sin(2 * math.pi * 190 * i / SR)
            + 0.35 * math.exp(-(i / SR) * 14) * rnd.uniform(-1, 1)
            for i in range(m)
        ]

    def hat():
        m = int(0.06 * SR)
        return [0.12 * math.exp(-(i / SR) * 70) * rnd.uniform(-1, 1) for i in range(m)]

    for bar in range(bars):
        t0 = bar * 4 * beat
        for k in (0, 2.5):
            add(t0 + k * beat, kick())
        for s in (1, 3):
            add(t0 + s * beat, snare())
        for h in range(8):
            add(t0 + h * beat / 2, hat())
    peak = max(abs(x) for x in out)
    g = db(-6.0) / peak
    return [x * g for x in out]


def bass_line(bars=4, bpm=100.0):
    """合成のベース (ノコギリ波を丸めた音)。1 小節に 4 音"""
    beat = 60.0 / bpm
    notes = [41.2, 41.2, 55.0, 49.0] * bars  # E1 E1 A1 G1
    out = []
    for f in notes:
        m = int(beat * SR)
        for i in range(m):
            t = i / SR
            env = min(1.0, t / 0.005) * math.exp(-t * 1.5)
            v = sum(math.sin(2 * math.pi * f * k * t) / k for k in range(1, 8))
            out.append(env * v)
    peak = max(abs(x) for x in out)
    g = db(-6.0) / peak
    return [x * g for x in out]


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    outdir = Path(sys.argv[1])
    outdir.mkdir(parents=True, exist_ok=True)

    sections = []
    signal = silence(SILENCE)

    def section(name, purpose, samples):
        nonlocal signal
        sections.append({"name": name, "start_sec": round(len(signal) / SR, 6),
                         "length_sec": round(len(samples) / SR, 6), "purpose": purpose})
        signal += samples + silence(SILENCE)

    levels = list(range(-40, 1, 2))
    section("level_steps_1k", "1 kHz を -40〜0 dBFS まで 2 dB ずつ 1.5 秒ずつ上げる。各段の終わりの出力で静的なかかり方 (入出力の曲線) を測る",
            level_steps(1000, levels, 1.5))

    signal += silence(SETTLE)  # 階段の 0 dBFS までの圧縮から戻りきってから、バーストを測る
    bursts = []
    for d in (0.05, 0.2, 1.0, 4.0):
        bursts += level_steps(1000, [-30], 2.0) + level_steps(1000, [-6], d) + level_steps(1000, [-30], 8.0)
    section("bursts_1k", "1 kHz の -30 dBFS の上に、-6 dBFS を 0.05 / 0.2 / 1 / 4 秒だけ重ねる。アタックと、2 段のリリース、直前の圧縮の長さで戻りが遅くなるか (光学セルの記憶) を測る",
            bursts)

    signal += silence(SETTLE)
    section("long_hold_1k", "1 kHz を -12 dBFS で 20 秒続けてから -30 dBFS に落とす。長く圧縮した後のリリース (数秒かかる戻り) を測る",
            level_steps(1000, [-30], 2.0) + level_steps(1000, [-12], 20.0) + level_steps(1000, [-30], 15.0))

    tones = []
    for f in (50, 100, 200, 1000, 5000, 10000):
        for lv in (-18, -6):
            tones.append(sine(f, lv, 2.0))
            tones.append(silence(0.5))
    section("tones", "50 / 100 / 200 / 1k / 5k / 10k Hz を -18 と -6 dBFS で 2 秒ずつ。倍音 (THD) と、周波数でかかり方が変わるか (HiFreq) を測る",
            [x for t in tones for x in t])

    section("pink_noise", "ピンクノイズ -18 dBFS RMS を 10 秒。広い帯域でのかかり方と周波数特性を測る", pink_noise(-18, 10.0))
    section("drums", "合成のドラム (ピーク -6 dBFS) を 4 小節。トランジェントへの反応を聴き比べる", drum_loop())
    section("bass", "合成のベース (ピーク -6 dBFS) を 4 小節。低域の歪みとリリースを聴き比べる", bass_line())

    path = outdir / "shime-comp-test-signal.wav"
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(3)
        w.setframerate(SR)
        frames = bytearray()
        for x in signal:
            v = max(-8388608, min(8388607, int(round(x * 8388607))))
            b = struct.pack("<i", v)[:3]
            frames += b + b
        w.writeframes(bytes(frames))

    meta = {"sample_rate": SR, "bit_depth": 24, "channels": 2, "total_sec": round(len(signal) / SR, 3),
            "reference": "-18 dBFS = 0 VU (CLA の説明書の基準)", "sections": sections}
    (outdir / "timeline.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"wrote {path} ({meta['total_sec']} s)")


if __name__ == "__main__":
    main()
