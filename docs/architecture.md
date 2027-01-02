# 構成

## フォルダ

```
skplugins/
├── CMakeLists.txt          ルート。依存 → 共有ライブラリ → plugins/* の順に足す
├── CMakePresets.json       dev (Debug + プラグインフォルダへコピー) / check (Release。CI と同じ) / release (配布用)
├── version.txt             全プラグイン共通の版番号 (major.minor)
├── cmake/
│   ├── Dependencies.cmake  JUCE・Catch2 の版の固定と取得
│   └── SkPlugin.cmake      skp_add_plugin()。全プラグイン共通の設定
├── libs/                   使い回す要素
│   ├── skp_dsp/            JUCE に依存しない DSP (ヘッダーのみ)。tests/ に単体テスト
│   ├── skp_core/           JUCE に依存する、UI 以外の部品 (アナライザーなど)。JUCE モジュール
│   └── skp_ui/             UI 部品。JUCE モジュール
├── plugins/
│   ├── _template/          ひな形 (ゲインだけのエフェクト)。毎回ビルドされる
│   └── <プラグイン>/
│       ├── CMakeLists.txt  skp_add_plugin() を呼ぶだけ
│       ├── assets/         ロゴの SVG などの素材 (決め方は CLAUDE.md の「進め方」)
│       ├── tools/          そのプラグインの測定の設定 (書き出す設定の一覧など)。ビルドの対象ではない
│       └── src/            PluginProcessor / PluginEditor
├── scripts/                check.sh / new-plugin.sh / package.sh / changed-plugins.sh
├── tools/
│   └── measure/            効果を測る道具 (Python)。テスト信号・VST3 の書き出し・解析・比較レポート
├── docs/
└── .claude/skills/         start-task / review-pr / sync-main / cleanup-worktrees
```

`plugins/` 直下で `CMakeLists.txt` を持つフォルダは、ルートの `CMakeLists.txt` が自動でビルド対象にする。登録する場所は無い。

## 使い回す要素の置き場所

| 置くもの | 置き場所 | JUCE への依存 | テスト |
| --- | --- | --- | --- |
| 信号処理の計算(フィルター、エンベロープ、dB 変換など) | `libs/skp_dsp` | なし | Catch2 で単体テストする |
| UI 部品(LookAndFeel、ノブ、メーターなど) | `libs/skp_ui` | あり | DAW で描画を確かめる(VST3 を手元のプラグインフォルダに入れる) |
| UI 以外で JUCE を使うもの(アナライザーの FFT など) | `libs/skp_core` | あり | DAW で表示を確かめる |
| ビルドの設定(会社名、フォーマット、版番号、コンパイルオプション) | `cmake/SkPlugin.cmake` | — | — |
| そのプラグインだけのもの | `plugins/<プラグイン>/src` | あり | — |
| 効果の測定の道具(テスト信号・書き出し・解析・比較レポート) | `tools/measure` | なし(Python。VST3 は pedalboard で読む) | 手元で流す。CI では流さない |
| あるプラグインの測定の設定(書き出す設定の一覧・区間の並び) | `plugins/<プラグイン>/tools` | — | — |

決め方:

- **2 つ目のプラグインで要るとわかった時点で `libs/` に移す。** 使うかどうかわからないものを先に `libs/` に作らない
- **信号処理は、JUCE の型を使わずに書けるなら `libs/skp_dsp` に置く。** JUCE をビルドせずにテストできるので、テストが速い
- **JUCE に依存する共有コードは、JUCE モジュールの形(`libs/skp_ui` と同じ形)にする。** 静的ライブラリにして JUCE のモジュールをリンクすると、プラグインの中に JUCE のコードが二重に入る(JUCE の CMake API のドキュメントの `juce_add_module` の節)
- JUCE に依存する共有コードで UI 以外のもの(アナライザー、パラメータの定義の補助、プリセット管理など)は `libs/skp_core`(JUCE モジュール)に置く。今あるのは、オーディオスレッドから UI へ信号を渡す `skp::core::SignalTap` と、ピンクノイズが水平に見えるスペクトルの計算 `skp::core::SpectrumAnalyzer`(NAGI EQ と HOMURA Saturator が使う。#35 で NAGI EQ から移した)
- `skp_core` は `juce_dsp` に依存するので、全プラグインにはリンクしない。使うプラグインの `CMakeLists.txt` で `target_link_libraries(<ターゲット> PRIVATE skp::skp_core)` とする

## 名前

- 共有コードの名前空間は `skp::dsp` / `skp::core` / `skp::ui`
- CMake のターゲットは `skp::dsp` / `skp::skp_core` / `skp::skp_ui`(JUCE モジュールは、フォルダ名と ID を同じにする決まりがある)
- プラグインのフォルダ名は小文字とハイフン(`tape-delay`)、ターゲット名とクラス名の接頭辞は PascalCase(`TapeDelay`)

## UI の方針

JUCE の標準の UI(`juce::Component` に自分で描画する)を基本にする。共有の見た目は `skp::ui::LookAndFeel` に集める。

UI に出す文字(パラメータ名・ラベル・単位・メニュー・ツールチップ・エラーなどのメッセージ)は英語にする。世界中の人が使うことを前提にするため。プラグイン名のロゴタイプ(日本語のローマ字を含む)はこの限りでない。プリセットの名前も、日本語のローマ字にしてよい(例: SORA Reverb の天気の名前「Yuudachi」。#48)。そのときは英語の意味を添えて出す。デザイン案の段階から英語で書き、日本語の文字(かな・漢字)を UI に入れない。

JUCE の UI は、部品の見た目が決まっているわけではなく、すべて自分で描ける:

- `Graphics` でパス・グラデーション・画像・文字を描く。`LookAndFeel` を差し替えると、スライダーやボタンなど標準部品の描画をまるごと置き換えられる
- SVG や画像を素材として読み込める(`juce_add_binary_data` でバイナリに埋め込む)
- 手間がかかるのは、CSS で 1 行で済むような表現(ぼかし・影・複雑なレイアウト・文字組み)と、表示を見ながらの調整(ホットリロードが無く、ビルドし直す)

ネイティブの UI で足りないプラグインが出てきたら、そのプラグインだけ WebView の UI(JUCE の `WebBrowserComponent`。UI を HTML / TypeScript で書く)にできる。`cmake/SkPlugin.cmake` は今 `JUCE_WEB_BROWSER=0` を全プラグインに付けているので、そのときにプラグインごとに選べるようにする。Node のビルドが加わるので、必要になるまで入れない。

## 依存

JUCE と Catch2 は `cmake/Dependencies.cmake` で版を固定し、configure のときに `git clone` で取ってくる。置き場は、メインの checkout の `.deps/<名前>-<版>`。worktree からビルドしても同じ場所を使うので、worktree ごとに clone し直さない。

共有するのはソースだけで、依存のビルドはビルドフォルダごと(`build/<preset>/_deps`)に分かれる。フォルダの名前に版が入るので、版を上げても、古い版を使っているほかの worktree のビルドには影響しない。使わなくなった版のフォルダは手で消す。

## CI のビルド

CI(`.github/workflows/ci.yml` の `check`)は、手元の `bash scripts/check.sh` と同じ preset(`check`)で configure・ビルド・テストを流す。違いは、時間を縮めるための次の 4 点だけ(#5・#39):

- **差分のあるプラグインだけをビルド・テストする。** 差分は、PR では base(チェックアウトした merge commit の第 1 親)との、master への push では push の前の head との差分。どのプラグインをビルドするかは `scripts/changed-plugins.sh` が決め、configure に `-DSKP_PLUGINS=<フォルダ名>;...` を渡す(ルートの `CMakeLists.txt` が、渡されたプラグインだけを足す。空なら全部)
  - `plugins/<フォルダ>/` の変更 → そのプラグインだけ(`_template` も同じ扱い)
  - 共通部分(`libs/`・`cmake/`・ルートの `CMakeLists.txt`・`CMakePresets.json`・`.github/workflows/ci.yml`・`version.txt`・`scripts/changed-plugins.sh`)の変更、または base を読めないとき → 全プラグイン
  - どちらにも関わらない変更だけ(`docs/`・`.claude/` など)→ `check` ジョブは動かすが、configure・ビルド・テストを飛ばして成功にする(`review-pr` スキルが `check` を待つので、ジョブ自体は飛ばさない)
  - master への push の実行は、コミットごとに別の concurrency のグループにし、取り消しも置き換えもさせない(取り消された実行の差分が、どこでもビルドされなくなるため)
  - 手元の `bash scripts/check.sh` は、いつも全プラグインをビルド・テストする
- **Windows は Ninja でビルドする。** 手元の既定(Visual Studio のジェネレーター)は、ファイル単位の並列が効きにくく、コンパイル結果のキャッシュも挟めない。ジェネレーターは preset ではなく、ワークフローの configure で `-G Ninja` を渡して変える(手元には Ninja を要求しない)
- **コンパイル結果を sccache でキャッシュする。** JUCE の版を変えないかぎり、JUCE 本体のコンパイルは前の実行の結果を使い回す。Release はリンク時最適化をするので、リンクの時間はキャッシュでは縮まない
- **依存(JUCE・Catch2)のソースの `.deps/` をキャッシュする。** キーは `cmake/Dependencies.cmake` の中身

キャッシュは master への push のときだけ保存し、PR の実行は読むだけにする。PR の実行は master のキャッシュを読める(GitHub の仕様)。PR ごとに保存すると、リポジトリあたりの容量の上限を PR のキャッシュが使い、master のキャッシュが追い出されやすくなる。

リリース(`release.yml`)は、Windows を Ninja にすることだけ CI とそろえ、キャッシュは使わない。配布物は毎回ソースから作る。
