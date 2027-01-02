# SHIME Comp の合わせ込みの設定

Waves CLA-2A / CLA-3A / CLA-76 と SHIME Comp に同じテスト信号を通し、かかり方・リリース・倍音を比べる(#36)。道具は `tools/measure`(使い方・測るもの・限界はその README)。ここには SHIME Comp 固有の設定と、表・値を作るスクリプトだけを置く。

| ファイル | 中身 |
|---|---|
| `references.json` | CLA に通して書き出す設定の一覧(16 本)。CLA-2A / CLA-3A は Peak Reduction を 4 段、CLA-76 は Revision Bluey・Attack 3・Release 4 で、Ratio 4 と All の Input を 4 段 |
| `sweep.json` | 表を作るための CLA の掃引(76 本)。CLA-2A は Peak Reduction 0〜100 を 5 刻み、CLA-3A は 0〜10 を 0.5 刻み、CLA-76 は Ratio 4 と All の Input -54〜-6 dB を 3 刻み |
| `make_curves.py` | 掃引を analyze した結果から `src/core/CurveData.h`(モードごとの沈み方の表と、Reduction に対する 2A の閾値)を書き出す |
| `fit.py` | シミュレーター(`tests/simulate.cpp`)を掃引に合わせ、モードごとの時定数と音色の値(`src/core/Voice.h` の `modeDefaults`)を探す |
| `shime.json` | SHIME Comp 本体の VST3 を、合わせ込みに使った CLA の書き出しと同じ閾値の設定で書き出す(12 本) |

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
- `references.json` / `sweep.json` の `file` は WaveShell のパス。シェルの版(ファイル名)はインストールした Waves の版で変わるので、合わなければ書き換える

## 表と値を作り直す

CLA の掃引から、沈み方の表・時定数と音色の値・閾値の補正を、この順に作る。後ろのものは前のものに依存するので、前を変えたら後ろも作り直す。

```bash
# 1. 掃引を書き出して数値にし (76 本、数分)、表を書き出す
m render --config plugins/shime-comp/tools/sweep.json --signal $O/test-signal.wav --out $O/sweep 2> >(grep -v '^objc\[' >&2)
m analyze --timeline $O/timeline.json --out $O/sweep.json $O/sweep/*.wav
build/measure/venv/bin/python -I plugins/shime-comp/tools/make_curves.py $O/sweep.json > plugins/shime-comp/src/core/CurveData.h

# 2. 時定数と音色を合わせる (1 回数十分。scipy が要る: build/measure/venv/bin/pip install scipy)
bash scripts/check.sh   # tests/ のシミュレーターをビルドする
build/measure/venv/bin/python -I plugins/shime-comp/tools/fit.py \
  --sim build/check/plugins/shime-comp/tests/shime_comp_simulate --timeline $O/timeline.json --renders $O/sweep \
  --mode 0 --targets sw2a_pr50:-17.28,sw2a_pr60:-23.46,sw2a_pr70:-29.59 \
  --fit attack,slowAttack,fastRelease,slowReleaseMin,slowReleaseMax,slowShare,memoryCharge,memoryDischarge,memoryFull,releaseSlope,attackSlope \
  feedback=1 attack=0.01 slowAttack=0.3 fastRelease=0.15 slowReleaseMin=1 slowReleaseMax=1.8 slowShare=0.3 \
  memoryCharge=2 memoryDischarge=10 memoryFull=10 releaseSlope=0.6 attackSlope=0.8
# 出た値を Voice.h の modeDefaults に書き写す

# 3. 閾値の補正 (Link の持ち上げと、0 VU で実際に沈む量をそろえる) を作り直す。
#    make_trim は Voice.h の値と表を組み込むので、書き写したあとでビルドし直してから流す
bash scripts/check.sh
build/check/plugins/shime-comp/tests/shime_comp_make_trim > plugins/shime-comp/src/core/TrimData.h
bash scripts/check.sh   # 作り直した補正を組み込む (補正が古いと、Link のテストが落ちる)
```

- `--targets` は「掃引の書き出しの名前:閾値 (dBFS)」。閾値は、その書き出しで 1 kHz の正弦波が 3 dB 沈む大きさ。いまの値は、各モードで閾値が -17・-24・-30 dBFS ほどになる 3 本を使った

  | モード | 書き出し:閾値 |
  |---|---|
  | 2A(`--mode 0`) | `sw2a_pr50:-17.28,sw2a_pr60:-23.46,sw2a_pr70:-29.59` |
  | 3A(`--mode 1`) | `sw3a_pr50:-15.14,sw3a_pr60:-21.63,sw3a_pr70:-26.21` |
  | 76(`--mode 2`) | `sw76_r4_in33:-17.14,sw76_r4_in27:-23.82,sw76_r4_in21:-30.42` |
  | 76 All(`--mode 3`) | `sw76_all_in33:-17.78,sw76_all_in27:-24.46,sw76_all_in21:-31.06` |

- 時定数を合わせたあと、`--tones` を付けてサイドチェーンのフィルター(`scFreq,scGain,scQ`)と 2 次の倍音(`h2`)を、時定数を固定して合わせた。高域の傾き(`shelfFreq` / `shelfGain`)は、圧縮していないときの周波数特性から手で決めた
- 4 モードとも、検出がフィードバック型(`feedback=1`)のほうが CLA に近かった。2A・76・76 All は振幅のまま、3A は dB の上で(`dbDomain=1`)包絡線を追う

## 本体と CLA を比べる

```bash
bash scripts/check.sh
m render --config plugins/shime-comp/tools/shime.json --signal $O/test-signal.wav --out $O/shime
m analyze --timeline $O/timeline.json --out $O/compare.json $O/sweep/sw2a_pr60.wav $O/shime/shime_sw2a_pr60.wav ...
m report --analysis $O/compare.json --out $O/compare.html sw2a_pr60=shime_sw2a_pr60 ...
```

CLA はメイクアップのゲイン(CLA-2A の Gain など)が入るので、ゲインそのものではなく、-40 dBFS のゲインからの差(GR)で比べる。
