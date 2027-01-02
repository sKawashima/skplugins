#!/usr/bin/env python3
"""テスト信号を VST3 に通して書き出す (pedalboard)。

    build/shime-comp-tools/venv/bin/python -I plugins/shime-comp/tools/render.py \
        --config plugins/shime-comp/tools/references.json \
        --signal build/shime-comp-calibration/shime-comp-test-signal.wav \
        --out build/shime-comp-calibration/renders [--only cla2a_pr40 ...]

render ごとにプラグインを読み込み直す (前の render の状態を持ち越さない)。
設定したあとの各パラメータの表示の値を <render>.json に残し、意図どおりに設定できたかを確かめられるようにする。
"""

import argparse
import json
import sys
from pathlib import Path

import numpy as np
import pedalboard
from pedalboard.io import AudioFile


def set_param(plugin, key, value):
    if key not in plugin.parameters:
        raise SystemExit(f"ERROR: {key} というパラメータが無い (ある名前: {', '.join(plugin.parameters)})")
    param = plugin.parameters[key]
    if isinstance(value, str):
        choices = [v for v in (param.valid_values or []) if str(v).strip() == value.strip()]
        if not choices:
            raise SystemExit(f"ERROR: {key} に {value!r} という選択肢が無い ({param.valid_values})")
        setattr(plugin, key, choices[0])
    else:
        setattr(plugin, key, value)


def render_one(file, name, params, signal, sr):
    plugin = pedalboard.load_plugin(file, plugin_name=name) if name else pedalboard.load_plugin(file)
    for k, v in params.items():
        set_param(plugin, k, v)
    applied = {k: plugin.parameters[k].string_value.strip() for k in params}
    out = plugin(signal, sr, reset=True)
    return out, applied


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", required=True)
    ap.add_argument("--signal", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*", help="書き出す render の名前 (省略で全部)")
    args = ap.parse_args()

    config = json.loads(Path(args.config).read_text(encoding="utf-8"))
    with AudioFile(args.signal) as f:
        signal = f.read(f.frames)
        sr = f.samplerate
    outdir = Path(args.out)
    outdir.mkdir(parents=True, exist_ok=True)

    done = 0
    for key, p in config["plugins"].items():
        for rname, rparams in p["renders"].items():
            if args.only and rname not in args.only:
                continue
            params = {**p.get("common", {}), **rparams}
            out, applied = render_one(p["file"], p.get("name"), params, signal, sr)
            with AudioFile(str(outdir / f"{rname}.wav"), "w", sr, out.shape[0], bit_depth=32) as f:
                f.write(out.astype(np.float32))  # 0 dBFS を超えた分も切らずに残す (32 bit 浮動小数点)
            meta = {"plugin": p.get("name") or p["file"], "requested": params, "applied": applied}
            (outdir / f"{rname}.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
            print(f"wrote {rname}.wav  " + ", ".join(f"{k}={v}" for k, v in applied.items()), flush=True)
            done += 1
    if done == 0:
        sys.exit("ERROR: 書き出す render が無い (--only の名前を確かめる)")


if __name__ == "__main__":
    main()
