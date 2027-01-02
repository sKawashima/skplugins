#!/usr/bin/env python3
"""プラグインの効果を測る道具の入り口。使い方は tools/measure/README.md。

    build/measure/venv/bin/python -I tools/measure/measure.py signal  --preset dynamics --out <フォルダ>
    build/measure/venv/bin/python -I tools/measure/measure.py render  --config <設定.json> --signal <信号.wav> --out <フォルダ>
    build/measure/venv/bin/python -I tools/measure/measure.py analyze --timeline <timeline.json> --out <analysis.json> <render.wav ...>
    build/measure/venv/bin/python -I tools/measure/measure.py report  --analysis <analysis.json ...> --out <report.html> <参照=自作 ...>
"""

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I で起動してもパッケージを読めるように

from skpmeasure import analysis, presets, render, report  # noqa: E402
from skpmeasure.signals import SignalBuilder  # noqa: E402


def cmd_signal(a):
    b = SignalBuilder()
    presets.PRESETS[a.preset](b)
    wav = b.write(a.out, a.stem)
    print(f"wrote {wav} ({b.length / b.sr:.2f} s) と timeline.json")


def cmd_render(a):
    render.render_all(a.config, a.signal, a.out, a.only)


def cmd_analyze(a):
    tl_path = Path(a.timeline)
    tl = json.loads(tl_path.read_text(encoding="utf-8"))
    x, sr = analysis.load(tl_path.parent / tl["signal"])
    out = {}
    if a.out and Path(a.out).exists() and a.append:
        out = json.loads(Path(a.out).read_text(encoding="utf-8"))
    for path in a.renders:
        path = Path(path)
        y, ysr = analysis.load(path)
        if ysr != sr:
            raise SystemExit(f"ERROR: {path} のサンプルレート ({ysr}) がテスト信号 ({sr}) と違う")
        r = analysis.analyze(x, y, sr, tl)
        meta = path.with_suffix(".json")
        if meta.exists():
            r["render"] = json.loads(meta.read_text(encoding="utf-8"))
        out[path.stem] = r
        print(analysis.summary(path.stem, r), flush=True)
    if a.out:
        Path(a.out).write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding="utf-8")


def cmd_report(a):
    results = {}
    for p in a.analysis:
        results.update(json.loads(Path(p).read_text(encoding="utf-8")))
    Path(a.out).write_text(report.build(results, a.pairs, a.title), encoding="utf-8")
    print(f"wrote {a.out}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("signal", help="テスト信号と timeline.json を作る")
    s.add_argument("--preset", choices=sorted(presets.PRESETS), required=True)
    s.add_argument("--out", required=True)
    s.add_argument("--stem", default="test-signal", help="WAV のファイル名 (拡張子なし)")
    s.set_defaults(func=cmd_signal)

    s = sub.add_parser("render", help="設定ファイルの VST3 にテスト信号を通して書き出す")
    s.add_argument("--config", required=True)
    s.add_argument("--signal", required=True)
    s.add_argument("--out", required=True)
    s.add_argument("--only", nargs="*", help="書き出す render の名前 (省略で全部)")
    s.set_defaults(func=cmd_render)

    s = sub.add_parser("analyze", help="書き出した音を数値にする")
    s.add_argument("--timeline", required=True)
    s.add_argument("--out", help="結果の JSON")
    s.add_argument("--append", action="store_true", help="--out の既存の結果に足す (同じ名前は上書き)")
    s.add_argument("renders", nargs="+")
    s.set_defaults(func=cmd_analyze)

    s = sub.add_parser("report", help="参照と自作を並べた HTML を作る")
    s.add_argument("--analysis", nargs="+", required=True)
    s.add_argument("--out", required=True)
    s.add_argument("--title", default="測定レポート")
    s.add_argument("pairs", nargs="+", help="参照=自作 (例: cla2a_pr40=shime_2a_r40)、または名前だけ")
    s.set_defaults(func=cmd_report)

    a = ap.parse_args()
    a.func(a)


if __name__ == "__main__":
    main()
