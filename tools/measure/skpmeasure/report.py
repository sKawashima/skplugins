"""解析の結果 (analysis.json) から、参照と自作を並べた HTML のレポートを作る。グラフは SVG をそのまま埋め込む (依存を増やさない)。

組は "参照=自作" の形で渡す (例: cla2a_pr40=shime_2a_r40)。"名前" だけなら 1 本だけを描く。差は 自作 − 参照。
合否 (許容差) はまだ出さない。
"""

import html
import json
import math

W, H = 640, 260
ML, MR, MT, MB = 56, 16, 12, 40
COLORS = ["var(--series-1)", "var(--series-2)"]

CSS = """
.viz-root { color-scheme: light; --surface-1:#ffffff; --surface-2:#f5f5f4; --text-primary:#191919; --text-secondary:#666666;
  --grid:#e4e4e2; --axis:#b5b5b2; --series-1:#257de0; --series-2:#f47230; }
@media (prefers-color-scheme: dark) { :root:where(:not([data-theme="light"])) .viz-root { color-scheme: dark; --surface-1:#191919;
  --surface-2:#242424; --text-primary:#efefef; --text-secondary:#9c9c9c; --grid:#2e2e2e; --axis:#555555; --series-1:#338ced; --series-2:#e76624; } }
:root[data-theme="dark"] .viz-root { color-scheme: dark; --surface-1:#191919; --surface-2:#242424; --text-primary:#efefef;
  --text-secondary:#9c9c9c; --grid:#2e2e2e; --axis:#555555; --series-1:#338ced; --series-2:#e76624; }
body { margin:0; }
.viz-root { background:var(--surface-1); color:var(--text-primary); font:14px/1.5 -apple-system, "Segoe UI", sans-serif; padding:24px 32px 64px; min-height:100vh; }
h1 { font-size:22px; margin:0 0 4px; } h2 { font-size:18px; margin:40px 0 4px; border-top:1px solid var(--grid); padding-top:24px; }
h3 { font-size:15px; margin:24px 0 4px; } .note, .meta { color:var(--text-secondary); font-size:13px; }
.grid { display:flex; flex-wrap:wrap; gap:16px 32px; }
.chart { position:relative; } .chart svg { display:block; overflow:visible; }
.chart .title { font-size:13px; font-weight:600; margin:8px 0 2px; }
.legend { display:flex; gap:16px; font-size:12px; color:var(--text-secondary); margin-bottom:2px; }
.legend i { display:inline-block; width:12px; height:3px; border-radius:2px; vertical-align:middle; margin-right:6px; }
.tip { position:absolute; pointer-events:none; background:var(--surface-2); border:1px solid var(--grid); border-radius:6px;
  padding:6px 8px; font-size:12px; white-space:nowrap; display:none; z-index:2; }
.tip i { display:inline-block; width:8px; height:8px; border-radius:50%; margin-right:6px; }
table { border-collapse:collapse; font-size:12px; font-variant-numeric:tabular-nums; margin:6px 0 12px; }
th, td { padding:3px 10px; text-align:right; border-bottom:1px solid var(--grid); } th { color:var(--text-secondary); font-weight:500; }
td:first-child, th:first-child, td.txt { text-align:left; }
details summary { cursor:pointer; color:var(--text-secondary); font-size:13px; }
"""

JS = """
document.querySelectorAll('.chart[data-chart]').forEach(function (c) {
  var d = JSON.parse(c.dataset.chart), svg = c.querySelector('svg'), tip = c.querySelector('.tip'), line = svg.querySelector('.cross');
  svg.addEventListener('mousemove', function (e) {
    var r = svg.getBoundingClientRect(), mx = e.clientX - r.left, rows = [], cx = null;
    d.series.forEach(function (s) {
      var best = null;
      s.pts.forEach(function (p) { if (best === null || Math.abs(p[2] - mx) < Math.abs(best[2] - mx)) best = p; });
      if (best) {
        if (cx === null) cx = best[2];
        // 名前は書き出しの名前 (設定ファイル) から来るので、HTML として解釈させない
        var row = document.createElement('div'), dot = document.createElement('i');
        dot.style.background = s.color;
        row.appendChild(dot);
        row.appendChild(document.createTextNode(s.label + ': ' + d.x + ' ' + best[0] + ', ' + d.y + ' ' + best[1]));
        rows.push(row);
      }
    });
    if (cx === null) return;
    line.setAttribute('x1', cx); line.setAttribute('x2', cx); line.style.display = '';
    tip.replaceChildren.apply(tip, rows); tip.style.display = 'block';
    tip.style.left = Math.min(mx + 14, r.width - tip.offsetWidth) + 'px'; tip.style.top = '28px';
  });
  svg.addEventListener('mouseleave', function () { tip.style.display = 'none'; line.style.display = 'none'; });
});
"""


def esc(v):
    return html.escape(str(v))


def fmt(v, nd=2):
    if v is None:
        return "—"
    if isinstance(v, float):
        t = f"{v:.{nd}f}"
        return t[1:] if t.startswith("-") and float(t) == 0 else t  # -0.00 を 0.00 にする
    return str(v)


def diff(a, b):
    return None if a is None or b is None else round(b - a, 3)


def nice_ticks(lo, hi, n=5):
    if hi - lo < 1e-9:
        lo, hi = lo - 1, hi + 1
    step = 10 ** math.floor(math.log10((hi - lo) / n))
    for m in (1, 2, 5, 10):
        if (hi - lo) / (step * m) <= n:
            step *= m
            break
    t0 = math.floor(lo / step) * step
    ticks = []
    t = t0
    while t <= hi + step * 1e-6:
        ticks.append(round(t, 10))
        t += step
    if ticks[-1] < hi:
        ticks.append(ticks[-1] + step)
    return ticks


def line_chart(title, series, x_label, y_label, logx=False, markers=True):
    """series: [(名前, [(x, y), ...])]。y が None の点は描かない"""
    series = [(n, [(x, y) for x, y in pts if y is not None and math.isfinite(y)]) for n, pts in series]
    allp = [p for _, pts in series for p in pts]
    if not allp:
        return f'<div class="chart"><div class="title">{esc(title)}</div><p class="note">値が無い</p></div>'
    xs = [p[0] for p in allp]
    ys = [p[1] for p in allp]
    if logx:
        xt = [v for v in (20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000) if min(xs) <= v <= max(xs)]
        x0, x1 = math.log10(min(xs)), math.log10(max(xs))
        fx = lambda v: math.log10(v)  # noqa: E731
    else:
        xt = nice_ticks(min(xs), max(xs))
        x0, x1 = xt[0], xt[-1]
        fx = lambda v: v  # noqa: E731
    yt = nice_ticks(min(ys), max(ys))
    y0, y1 = yt[0], yt[-1]
    pw, ph = W - ML - MR, H - MT - MB
    px = lambda v: ML + (fx(v) - x0) / ((x1 - x0) or 1) * pw  # noqa: E731
    py = lambda v: MT + (1 - (v - y0) / ((y1 - y0) or 1)) * ph  # noqa: E731
    g = []
    for t in yt:
        g.append(f'<line x1="{ML}" x2="{W - MR}" y1="{py(t):.1f}" y2="{py(t):.1f}" stroke="var(--grid)"/>'
                 f'<text x="{ML - 8}" y="{py(t) + 4:.1f}" text-anchor="end" font-size="11" fill="var(--text-secondary)">{t:g}</text>')
    for t in xt:
        lab = f"{t / 1000:g}k" if logx and t >= 1000 else f"{t:g}"
        g.append(f'<line x1="{px(t):.1f}" x2="{px(t):.1f}" y1="{MT}" y2="{H - MB}" stroke="var(--grid)"/>'
                 f'<text x="{px(t):.1f}" y="{H - MB + 16}" text-anchor="middle" font-size="11" fill="var(--text-secondary)">{lab}</text>')
    g.append(f'<line x1="{ML}" x2="{W - MR}" y1="{H - MB}" y2="{H - MB}" stroke="var(--axis)"/>')
    g.append(f'<text x="{ML + pw / 2}" y="{H - 6}" text-anchor="middle" font-size="12" fill="var(--text-secondary)">{esc(x_label)}</text>')
    g.append(f'<text x="14" y="{MT + ph / 2}" text-anchor="middle" font-size="12" fill="var(--text-secondary)" transform="rotate(-90 14 {MT + ph / 2})">{esc(y_label)}</text>')
    data = {"x": x_label, "y": y_label, "series": []}
    for i, (name, pts) in enumerate(series):
        c = COLORS[i % len(COLORS)]
        d = " ".join(f"{'M' if j == 0 else 'L'}{px(x):.1f},{py(y):.1f}" for j, (x, y) in enumerate(pts))
        g.append(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>')
        if markers and len(pts) <= 60:
            g += [f'<circle cx="{px(x):.1f}" cy="{py(y):.1f}" r="4" fill="{c}" stroke="var(--surface-1)" stroke-width="2"/>' for x, y in pts]
        step = max(1, len(pts) // 400)  # ホバー用の点は間引く
        data["series"].append({"label": name, "color": c, "pts": [[round(x, 4), round(y, 2), round(px(x), 1)] for x, y in pts[::step]]})
    g.append(f'<line class="cross" x1="0" x2="0" y1="{MT}" y2="{H - MB}" stroke="var(--axis)" stroke-dasharray="3 3" style="display:none"/>')
    legend = "".join(f'<span><i style="background:{COLORS[i % 2]}"></i>{esc(n)}</span>' for i, (n, _) in enumerate(series)) if len(series) > 1 else ""
    return (f'<div class="chart" data-chart="{esc(json.dumps(data, ensure_ascii=False))}"><div class="title">{esc(title)}</div>'
            f'<div class="legend">{legend}</div><svg width="{W}" height="{H}" role="img" aria-label="{esc(title)}">{"".join(g)}</svg><div class="tip"></div></div>')


def table(head, rows, nd=2):
    """文字の列は左、数値の列は右に揃える"""
    h = "".join(f"<th>{esc(c)}</th>" for c in head)
    b = "".join("<tr>" + "".join(f'<td class="txt">{esc(v)}</td>' if isinstance(v, str) else f"<td>{esc(fmt(v, nd))}</td>" for v in r) + "</tr>" for r in rows)
    return f"<table><thead><tr>{h}</tr></thead><tbody>{b}</tbody></table>"


def vals(a, b, key):
    """参照・自作・差の 3 列 (自作が無ければ参照だけ)"""
    va = a.get(key) if a else None
    if b is None:
        return [va]
    vb = b.get(key)
    return [va, vb, diff(va, vb)]


def by_key(items, key):
    """自作の行を、参照の行と同じキー (入力レベル・バーストの長さ・周波数など) で引けるようにする"""
    return {key(v): v for v in items}


def section_html(name, sa, sb, names):
    two = sb is not None
    cols = lambda label: [f"{label} {names[0]}", f"{label} {names[1]}", f"{label} 差"] if two else [label]  # noqa: E731
    out = [f'<h3>{esc(name)}</h3>']
    kind = sa["kind"]
    ser = lambda f: [(names[0], f(sa))] + ([(names[1], f(sb))] if two else [])  # noqa: E731
    if kind == "steps":
        out.append(line_chart("静的な GR", ser(lambda s: [(p["in_dbfs"], p["gr_db"]) for p in s["points"]]), "入力 (dBFS)", "GR (dB)"))
        mb = by_key(sb["points"], lambda v: v["in_dbfs"]) if two else {}
        rows = [[p["in_dbfs"]] + vals(p, mb.get(p["in_dbfs"], {}) if two else None, "gr_db") for p in sa["points"]]
        out.append(table(["入力 (dBFS)"] + cols("GR (dB)"), rows))
    elif kind == "bursts":
        charts = []
        mb = by_key(sb["bursts"], lambda v: v["burst_sec"]) if two else {}
        for ba in sa["bursts"]:
            bb = mb.get(ba["burst_sec"])

            def env(bx):
                e = bx["envelope"]
                return [(round(j * e["dt_sec"] - e["burst_start_sec"], 4), v) for j, v in enumerate(e["gr_db"])]

            charts.append(line_chart(f"GR の包絡線 (バースト {ba['burst_sec']} 秒)", [(names[0], env(ba))] + ([(names[1], env(bb) if bb else [])] if two else []),
                                     "バーストの始まりからの時間 (秒)", "GR (dB)", markers=False))
        out.append('<div class="grid">' + "".join(charts) + "</div>")
        keys = [("background_gr_db", "下地の GR (dB)"), ("peak_gr_db", "最大の GR (dB)"), ("attack_63_sec", "アタック 63% (秒)"),
                ("release_half_sec", "リリース 1/2 (秒)"), ("release_tenth_sec", "リリース 1/10 (秒)")]
        rows = []
        for ba in sa["bursts"]:
            bb = mb.get(ba["burst_sec"], {}) if two else None
            rows += [[ba["burst_sec"], label] + vals(ba, bb, k) for k, label in keys]
        out.append(table(["バースト (秒)", "項目"] + (list(names) + ["差"] if two else [names[0]]), rows, nd=3))
    elif kind == "tones":
        levels = sorted({t["in_dbfs"] for t in sa["tones"]})
        charts = [line_chart(f"THD ({lv} dBFS)", ser(lambda s, lv=lv: [(t["freq"], t["thd_pct"]) for t in s["tones"] if t["in_dbfs"] == lv]),
                             "周波数 (Hz)", "THD (%)", logx=True) for lv in levels]
        out.append('<div class="grid">' + "".join(charts) + "</div>")
        mb = by_key(sb["tones"], lambda v: (v["freq"], v["in_dbfs"])) if two else {}
        rows = [[t["freq"], t["in_dbfs"]] + vals(t, mb.get((t["freq"], t["in_dbfs"]), {}) if two else None, "gain_db")
                + vals(t, mb.get((t["freq"], t["in_dbfs"]), {}) if two else None, "thd_pct") for t in sa["tones"]]
        out.append(table(["周波数 (Hz)", "入力 (dBFS)"] + cols("ゲイン (dB)") + cols("THD (%)"), rows))
    elif kind == "noise":
        out.append(line_chart("周波数特性 (ピンクノイズ、1/3 オクターブ)", ser(lambda s: [(p["hz"], p["gain_db"]) for p in s["bands"]]), "周波数 (Hz)", "ゲイン (dB)", logx=True))
        mb = by_key(sb["bands"], lambda v: v["hz"]) if two else {}
        rows = [[p["hz"]] + vals(p, mb.get(p["hz"], {}) if two else None, "gain_db") for p in sa["bands"]]
        out.append(f"<details><summary>表で見る</summary>{table(['周波数 (Hz)'] + cols('ゲイン (dB)'), rows)}</details>")
    elif kind == "music":
        keys = [("gain_db", "ゲイン (RMS, dB)"), ("out_rms_dbfs", "出力の RMS (dBFS)"), ("out_peak_dbfs", "出力のピーク (dBFS)"), ("out_crest_db", "出力のクレストファクター (dB)")]
        out.append(table(["項目"] + (list(names) + ["差"] if two else [names[0]]), [[label] + vals(sa, sb, k) for k, label in keys]))
    return "".join(out)


def render_meta(r):
    m = r.get("render")
    if not m:
        return ""
    applied = ", ".join(f"{k}={v}" for k, v in m.get("applied", {}).items())
    return f'<div class="meta">{esc(m.get("plugin", ""))}: {esc(applied)}</div>'


def build(results, pairs, title="測定レポート"):
    body = [f"<h1>{esc(title)}</h1>",
            '<p class="note">差は「右 − 左」(自作 − 参照)。行は入力レベル・周波数などの値で突き合わせ、片方にしか無い行は「—」にする。GR は基準のゲイン (最初の階段のいちばん小さい段) からの差。'
            "アタックは 5 ms の窓で測るので、1 ms 未満は分けられない。合否 (許容差) はまだ出していない。</p>"]
    for pair in pairs:
        names = pair.split("=") if "=" in pair else [pair]
        for n in names:
            if n not in results:
                raise SystemExit(f"ERROR: {n} の結果が無い (ある名前: {', '.join(results)})")
        ra = results[names[0]]
        rb = results[names[1]] if len(names) > 1 else None
        body.append(f"<h2>{esc(' と '.join(names))}</h2>")
        body.append(render_meta(ra) + (render_meta(rb) if rb else ""))
        body.append(f'<div class="meta">遅延: {" / ".join(str(results[n]["latency_samples"]) for n in names)} サンプル。極性: '
                    f'{" / ".join("反転" if results[n].get("polarity", 1) < 0 else "正" for n in names)}</div>')
        for sname, sa in ra["sections"].items():
            sb = rb["sections"].get(sname) if rb else None
            if rb and sb is None:
                body.append(f'<h3>{esc(sname)}</h3><p class="note">{esc(names[1])} にこの区間が無い</p>')
                continue
            body.append(section_html(sname, sa, sb, names))
    return (f'<!DOCTYPE html><html lang="ja"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>{esc(title)}</title><style>{CSS}</style></head>'
            f'<body><div class="viz-root">{"".join(body)}</div><script>{JS}</script></body></html>')
