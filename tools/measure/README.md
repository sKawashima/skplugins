# 測定の道具 (tools/measure)

参照のプラグイン(Waves など)と自作のプラグインに同じテスト信号を通し、かかり方・リリース・倍音・周波数特性を数値とグラフで比べる。どのプラグインでも使える部品をここに置き、プラグイン固有の設定(書き出す設定の一覧、区間の並び)は `plugins/<プラグイン>/tools/` に置く(#44)。

手元だけで流す。CI では流さない(参照のプラグインはライセンスの都合で CI に入れられない)。

## 準備

```bash
bash tools/measure/setup.sh   # build/measure/venv に numpy と pedalboard を入れる
```

## 流れ

```bash
m() { build/measure/venv/bin/python -I tools/measure/measure.py "$@"; }   # zsh でも bash でも動く
O=build/measure/<名前>   # 出力 (build/ は gitignore 済み)

# 1. テスト信号 (48 kHz・24 bit) と、区間の時刻と中身 (timeline.json) を作る
m signal --preset dynamics --out $O

# 2. 設定ファイルの VST3 に通して書き出す (32 bit 浮動小数点。0 dBFS を超えても切らない)
m render --config plugins/<プラグイン>/tools/references.json --signal $O/test-signal.wav --out $O/renders

# 3. 数値にする
m analyze --timeline $O/timeline.json --out $O/analysis.json $O/renders/*.wav

# 4. 参照と自作を並べた HTML を作る (参照=自作。名前だけなら 1 本だけ描く)
m report --analysis $O/analysis.json --out $O/report.html <参照>=<自作> ...
```

試すだけなら、ひな形のゲインを 2 通りに書き出す例がある(`bash scripts/check.sh` でビルドしてから): `--config tools/measure/examples/template-gain.json`

## 部品

| ファイル | 中身 |
|---|---|
| `measure.py` | 入り口(`signal` / `render` / `analyze` / `report`) |
| `skpmeasure/signals.py` | テスト信号の部品と `SignalBuilder`。区間を足すと、種類 (kind) とパラメータを timeline.json に残す |
| `skpmeasure/presets.py` | 決まった区間の並び。`dynamics`(コンプ・リミッター向け、約 3 分 20 秒)と `tonal`(EQ・サチュレーター向け、約 1 分) |
| `skpmeasure/render.py` | pedalboard で VST3 を読み込み、設定してから書き出す。設定したあとの表示の値を `<render>.json` に残す |
| `skpmeasure/analysis.py` | 区間の種類ごとの測り方 |
| `skpmeasure/report.py` | 比較の HTML。グラフは SVG をそのまま埋め込む(依存を増やさない) |

### 設定ファイル (render)

```json
{
  "plugins": {
    "<キー>": {
      "file": "<.vst3 のパス。相対パスはリポジトリのルートから (自作は build/check/plugins/...)>",
      "name": "<シェルの中のプラグインの名前。Waves は WaveShell の中の CLA-2A Stereo など。1 つだけなら省く>",
      "common": { "<パラメータ>": "<値>" },
      "renders": { "<書き出しの名前>": { "<パラメータ>": "<値>" } }
    }
  }
}
```

- 値は、数値はプラグインの表示の単位、文字列は選択肢の名前(前後の空白は無視)。`common` は各 render に先に当てる
- render ごとにプラグインを読み込み直す(前の render の状態を持ち越さない)
- Waves のシェルの版(ファイル名)はインストールした Waves の版で変わる。読み込むと、Waves の内部ライブラリのクラスの重複の警告が標準エラーにたくさん出るが、処理には支障がない(`2>/dev/null` で隠せる)

### 区間の並びを自分で組む

プリセットで足りなければ、プラグインの `tools/` に小さなスクリプトを置いて組む。`music(..., align=True)` の区間が 1 つは要る(遅延を合わせるため)。

```python
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/measure"))
from skpmeasure import presets
from skpmeasure.signals import SignalBuilder

b = SignalBuilder()
presets.dynamics(b)
b.tones("hf_tones", freqs=[8000, 12000, 16000], levels=[-12])
b.write(sys.argv[1])
```

## 測るもの (analyze)

| 区間の種類 | 測るもの |
|---|---|
| `steps` | 正弦波の階段の各段の終わり 0.5 秒で、入力と出力の RMS から出すゲインと GR |
| `bursts` | 下地のレベルの上に大きい音を重ねたときの、下地の GR、バーストの中の最大の GR、アタック(下地から最大までの 63% に届く時間)、バーストの終わりから下地の GR との差が半分・1/10 に戻るまでの時間、GR の包絡線 |
| `tones` | 各正弦波の真ん中の半分での、2〜5 次の倍音(基本波に対する dB)、THD、ゲイン |
| `noise` | ピンクノイズの、1/3 オクターブの帯域ごとのゲイン(周波数特性) |
| `music` | 合成のドラム・ベースの、入出力の RMS・ピーク・クレストファクター |

- GR は、最初の `steps` 区間のいちばん小さいレベルの段で測ったゲインを基準にする(`steps` が無ければ 0 dB)。その段でもかかる深い設定では、GR を小さめに測る
- ゲインは 5 ms の窓ごとの RMS の差で測るので、アタックは 1 ms 未満を分けられない
- 下地の GR は、バーストの直前 0.2 秒の平均。下地でも圧縮され続ける深い設定でも比べられるよう、0 dB ではなく下地の GR へ戻るまでを測る。区間の終わりまでに戻らなければ `null`。GR が下地より 0.5 dB 以上深くならない設定では、アタックとリリースは `null`
- プラグインの遅延は、`align=True` の区間(既定はドラム)の相互相関の絶対値の最大で合わせる(50 ms まで)。極性が反転していれば `polarity` が -1 になる(ゲインは RMS で測るので、極性は GR などに影響しない)
- 基本波が出ていない(無音の)正弦波では、倍音と THD は `null`
- 比較のレポートは差(自作 − 参照)を出すだけで、合否(許容差)はまだ出さない
