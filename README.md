# skplugins

オーディオプラグインの monorepo。JUCE + CMake で、VST3 / AU / Standalone を出力します(macOS / Windows)。

## 必要なもの

- CMake 3.25 以上
- macOS: Xcode か Command Line Tools / Windows: Visual Studio 2022(C++ によるデスクトップ開発)
- Git(初回の configure で JUCE と Catch2 を取ってきます)

## 使い方

```bash
# 検証 (CI と同じ): configure → 全プラグインのビルド → 単体テスト
bash scripts/check.sh

# 開発用のビルド。ビルド後に OS のプラグインフォルダへコピーされ、DAW から読める
cmake --preset dev
cmake --build --preset dev

# 新しいプラグインを plugins/_template から作る
bash scripts/new-plugin.sh tape-delay TapeDelay Tpdl "Tape Delay"
```

成果物は `build/<preset>/plugins/<フォルダ名>/<ターゲット名>_artefacts/` に出ます。

## リリース

master にマージするたびに、CI が全プラグインを macOS / Windows 向けにビルドして [Releases](https://github.com/sKawashima/skplugins/releases) で公開します。仕組みは [docs/release.md](docs/release.md)。

## 構成

```
version.txt       全プラグイン共通の版番号 (major.minor)
cmake/            依存の版 (Dependencies.cmake) と、プラグインの共通設定 (SkPlugin.cmake)
libs/skp_dsp/     JUCE に依存しない DSP。単体テストつき
libs/skp_ui/      使い回す UI 部品 (JUCE モジュール)
plugins/          プラグイン 1 つにつき 1 フォルダ。_template がひな形
scripts/          check.sh / new-plugin.sh / package.sh
docs/             設計の決めごと
.claude/skills/   開発ワークフロー (start-task / review-pr / sync-main / cleanup-worktrees)
```

詳しくは [docs/architecture.md](docs/architecture.md)・[docs/plugin-formats.md](docs/plugin-formats.md)・[docs/release.md](docs/release.md)。

## ライセンス

JUCE を AGPLv3 で利用しています。このリポジトリ自体のライセンスは未定です(JUCE を AGPLv3 で使うかぎり、配布するプラグインは AGPLv3 と両立するライセンスにする必要があります)。
