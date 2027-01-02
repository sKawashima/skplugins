"""テスト信号を VST3 に通して書き出す (pedalboard)。参照のプラグインも、自作のビルド成果物も同じ形の設定で扱う。

設定ファイル (JSON) の形:

    {
      "plugins": {
        "<キー>": {
          "file": "<.vst3 のパス。相対パスはリポジトリのルートから>",
          "name": "<シェル (Waves の WaveShell など) の中のプラグインの名前。1 つだけなら省く>",
          "common": { "<パラメータ>": <値>, ... },
          "renders": { "<書き出しの名前>": { "<パラメータ>": <値>, ... }, ... }
        }
      }
    }

値は、数値はプラグインの表示の単位、文字列は選択肢の名前 (前後の空白は無視)。common は各 render に先に当てる。
render ごとにプラグインを読み込み直し (前の render の状態を持ち越さない)、設定したあとの表示の値を <render>.json に残す。
"""

import json
import subprocess
from pathlib import Path

import numpy as np
import pedalboard
from pedalboard.io import AudioFile


def repo_root():
    return Path(subprocess.run(["git", "rev-parse", "--show-toplevel"], capture_output=True, text=True, check=True).stdout.strip())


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
    plugin = pedalboard.load_plugin(str(file), plugin_name=name) if name else pedalboard.load_plugin(str(file))
    for k, v in params.items():
        set_param(plugin, k, v)
    applied = {k: plugin.parameters[k].string_value.strip() for k in params}
    return plugin(signal, sr, reset=True), applied


def render_all(config_path, signal_path, outdir, only=None):
    config = json.loads(Path(config_path).read_text(encoding="utf-8"))
    with AudioFile(str(signal_path)) as f:
        signal = f.read(f.frames)
        sr = f.samplerate
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    root = repo_root()
    done = 0
    for key, p in config["plugins"].items():
        file = Path(p["file"])
        if not file.is_absolute():
            file = root / file
        todo = [(r, v) for r, v in p["renders"].items() if not only or r in only]
        if todo and not file.exists():
            raise SystemExit(f"ERROR: {key} の {file} が無い (自作のプラグインなら先にビルドする)")
        for rname, rparams in todo:
            params = {**p.get("common", {}), **rparams}
            out, applied = render_one(file, p.get("name"), params, signal, sr)
            with AudioFile(str(outdir / f"{rname}.wav"), "w", sr, out.shape[0], bit_depth=32) as f:
                f.write(out.astype(np.float32))  # 0 dBFS を超えた分も切らずに残す (32 bit 浮動小数点)
            meta = {"plugin": p.get("name") or file.name, "file": str(file), "requested": params, "applied": applied}
            (outdir / f"{rname}.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
            print(f"wrote {rname}.wav  " + ", ".join(f"{k}={v}" for k, v in applied.items()), flush=True)
            done += 1
    if done == 0:
        raise SystemExit("ERROR: 書き出す render が無い (--only の名前を確かめる)")
