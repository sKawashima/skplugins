# SHIME Comp の合わせ込みの道具

Waves CLA-2A / CLA-3A / CLA-76 と SHIME Comp に同じテスト信号を通し、かかり方・リリース・倍音を数値で比べる(#36)。Waves のライセンスが要るので、手元の Mac だけで流す。CI では流さない。

## 準備

```bash
bash plugins/shime-comp/tools/setup.sh   # build/shime-comp-tools/venv に pedalboard と numpy を入れる
```

## 流れ

```bash
V=build/shime-comp-tools/venv/bin/python
C=build/shime-comp-calibration

# 1. テスト信号 (48 kHz・24 bit・約 3 分 20 秒) と、区間の時刻 (timeline.json) を作る
python3 plugins/shime-comp/tools/make_test_signals.py $C

# 2. references.json の設定で CLA に通して書き出す (32 bit 浮動小数点。0 dBFS を超えても切らない)
$V -I plugins/shime-comp/tools/render.py --config plugins/shime-comp/tools/references.json \
    --signal $C/shime-comp-test-signal.wav --out $C/renders

# 3. 数値にする (--json で全部の値を保存)
$V -I plugins/shime-comp/tools/analyze.py --signal $C/shime-comp-test-signal.wav \
    --timeline $C/timeline.json --json $C/analysis.json $C/renders/*.wav
```

- `render.py` は、render ごとにプラグインを読み込み直す。設定したあとの表示の値を `<render>.json` に残すので、意図どおりに設定できたかを確かめられる
- Waves のプラグインは 1 つの `.vst3`(WaveShell)にまとまっている。`references.json` の `file` にシェル、`name` にプラグインの名前(`CLA-2A Stereo` など)を書く。シェルの版はインストールした Waves の版で変わる
- 読み込むと、Waves の内部ライブラリのクラスの重複の警告が標準エラーにたくさん出る。処理には支障がない(`2>/dev/null` で隠せる)

## analyze.py が測るもの

| 名前 | 中身 |
|---|---|
| `static` | 1 kHz の階段(-40〜0 dBFS、2 dB 刻み)の各段で、入力と出力の RMS から出すゲインと GR |
| `bursts` | -30 dBFS の上に -6 dBFS を 0.05 / 0.2 / 1 / 4 秒重ねたときの、下地の GR、バーストの中の最大の GR、アタック(下地から最大までの 63% まで)、バーストの終わりから、下地の GR との差が半分・1/10 に戻るまでの時間 |
| `hold` | -12 dBFS を 20 秒続けてから落としたあと、下地の GR との差が半分・1/10 に戻るまでの時間 |
| `thd` | 50 Hz〜10 kHz の正弦波(-18 / -6 dBFS)の、2〜5 次の倍音と THD |

- GR は、1 kHz の -40 dBFS で測ったゲインを基準にする。-40 dBFS でもかかる深い設定では、GR を小さめに測る
- 下地の GR(`background_gr_db`)は、バースト・hold の直前 0.2 秒の -30 dBFS でかかっている GR の平均。下地でも圧縮され続ける深い設定でも、リリースを比べられるよう、0 dB ではなく下地の GR へ戻るまでを測る
- 区間の終わりまでに下地の GR との差が半分・1/10 まで戻らなければ、`release_half_sec` / `release_tenth_sec` は `null` になる
- バースト・hold で GR が下地より 0.5 dB 以上深くならない(ほとんどかからない)設定では、アタックとリリースは測らず `null` にする
- プラグインの遅延は、ドラムの区間の相互相関で合わせる
