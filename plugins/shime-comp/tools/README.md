# SHIME Comp の合わせ込みの設定

Waves CLA-2A / CLA-3A / CLA-76 と SHIME Comp に同じテスト信号を通し、かかり方・リリース・倍音を比べる(#36)。道具は `tools/measure`(使い方・測るもの・限界はその README)。ここには SHIME Comp 固有の設定だけを置く。

- `references.json` — CLA に通して書き出す設定の一覧(16 本)。CLA-2A / CLA-3A は Peak Reduction を 4 段、CLA-76 は Revision Bluey・Attack 3・Release 4 で、Ratio 4 と All の Input を 4 段

Waves のライセンスが要るので、手元の Mac だけで流す。CI では流さない。

## 流れ

```bash
bash tools/measure/setup.sh
m() { build/measure/venv/bin/python -I tools/measure/measure.py "$@"; }   # zsh でも bash でも動く
O=build/measure/shime-comp

m signal --preset dynamics --out $O
m render --config plugins/shime-comp/tools/references.json --signal $O/test-signal.wav --out $O/renders 2> >(grep -v '^objc\[' >&2)
m analyze --timeline $O/timeline.json --out $O/analysis.json $O/renders/*.wav
m report --analysis $O/analysis.json --out $O/report.html cla2a_pr60=<SHIME Comp の書き出しの名前> ...
```

- render の標準エラーからは、Waves を読み込むと大量に出るクラスの重複の警告(`objc[...]` で始まる行。処理には支障がない)だけを除く。エラーはそのまま出る
- `references.json` の `file` は WaveShell のパス。シェルの版(ファイル名)はインストールした Waves の版で変わるので、合わなければ書き換える
- SHIME Comp 本体の書き出しの設定は、プラグイン本体の PR で足す
