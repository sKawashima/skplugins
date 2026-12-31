# 出力フォーマットとプラグインの ID

## 出力するもの

| フォーマット | macOS | Windows | 条件 |
| --- | --- | --- | --- |
| VST3 | ○ | ○ | 常に |
| AU (AUv2) | ○ | — | 常に(AU は macOS だけの規格) |

全プラグイン共通で、`cmake/SkPlugin.cmake` の `SKP_PLUGIN_FORMATS` が決める。

## VST2 は出さない

VST3 と AU だけを出すと決めた(2026-12-31)。VST2 はビルドに Steinberg の VST2 SDK が要り、JUCE には入っていない(JUCE の CMake API のドキュメント: `FORMATS` に `VST` を渡すには、先に `juce_set_vst2_sdk_path` を呼ぶ必要がある)。SDK は持っていない。

## Standalone は作らない

Standalone 版は配布せず、UI の確認だけに使っていたが、CI の時間を減らすためにビルドもやめた(2026-12-31、#22)。UI は、VST3 を手元のプラグインフォルダに入れて DAW で確かめる(`docs/release.md` の「手元のプラグインフォルダに入れる」)。

## リリース後に変えられないもの

次のものは、DAW が保存済みのセッションやプリセットからプラグインとパラメータを探すのに使う。一度配布したあとに変えると、既存のセッションがプラグインを見つけられなくなる、またはパラメータの値が戻らなくなる。

| もの | 決めている場所 | 今の値 |
| --- | --- | --- |
| メーカーコード(4 文字) | `cmake/SkPlugin.cmake` の `SKP_MANUFACTURER_CODE` | `Skry` |
| `PLUGIN_CODE`(4 文字。プラグインごと) | `plugins/<プラグイン>/CMakeLists.txt` | — |
| Bundle ID | `SKP_BUNDLE_ID_PREFIX` + ターゲット名の小文字 | `com.skryustudio.<ターゲット名の小文字>` |
| パラメータの ID とバージョン | 各プラグインの `juce::ParameterID` | — |
| `JUCE_VST3_CAN_REPLACE_VST2` | `cmake/SkPlugin.cmake` | `0` |

- メーカーコードと `PLUGIN_CODE` は AU の制約に合わせる(JUCE の CMake API のドキュメント)。メーカーコードは先頭だけ大文字。`PLUGIN_CODE` は大文字がちょうど 1 つ
- `JUCE_VST3_CAN_REPLACE_VST2` は `0` のままにする。`1` にすると VST3 の ID が VST2 と互換の形に変わるので、配布したあとに切り替えると、既存のセッションがプラグインを見つけられなくなる。VST2 を出さないので `1` にする理由が無い

会社名は `sKryu Studio`。メーカーコードは、JUCE の CMake API のドキュメントにある GarageBand の条件(先頭が大文字、残りが小文字)に合わせて `Skry` にした(2026-12-31)。

## 動作の確認

今あるのは、ビルドが通ることの確認(`bash scripts/check.sh` と CI)と、`libs/skp_dsp` の単体テストだけ。プラグインが各フォーマットのホストで正しく読み込まれるかの自動検証は、まだ入れていない。入れる候補:

- [pluginval](https://github.com/Tracktion/pluginval) — VST3 / AU をホストとして読み込んで検査するツール
- `auval` — macOS 標準の AU の検証ツール。プラグインを `~/Library/Audio/Plug-Ins/Components` に置いてから流す
