# リリース

master にマージするたびに、`.github/workflows/release.yml` が全プラグインをビルドして GitHub Releases で公開する。手で実行することもできる(Actions の画面から `release` を実行。master だけ)。

## 決めたこと(2026-12-31)

- **リリースは 1 回のマージにつき 1 つ。** その中に、プラグインごと・OS ごとの zip を並べる。変更の無いプラグインも毎回ビルドし直す
- **版番号は全プラグイン共通。** `version.txt` の major.minor に、ワークフローの実行番号を patch として付ける(例: `0.1.42`、タグは `v0.1.42`)。リポジトリには書き戻さない。minor 以上を上げたいときだけ `version.txt` を手で変える
- **配布するのは VST3 と AU。** Standalone 版はビルドしない(`docs/plugin-formats.md`)
- **ひな形(`plugins/_template`)は配布しない。** 配布するプラグインが 1 つも無いときは、リリースを作らずに終わる
- **macOS は universal binary**(Apple Silicon と Intel の両方で動く。`release` preset の `CMAKE_OSX_ARCHITECTURES`)
- **Apple の署名と notarization はしていない。** 利用者は、プラグインを置いたあとに隔離属性を外す(手順はリリースの説明文に入る)。署名の対応は #2

## 流れ

1. `create-release` — 配布するプラグインを数え、版番号を決めて、下書きのリリースを作る
2. `build`(macOS / Windows) — `cmake --preset release -DSKP_VERSION=<版番号>` でビルドし、`scripts/package.sh` で zip にして、artifact として渡す。取ってきた依存(JUCE・Catch2)のコードを動かすジョブなので、リポジトリに書き込めるトークンは渡さない
3. `publish` — OS ごとの zip の数がプラグインの数と合っていることを確かめてから、下書きのリリースに上げて公開する。合わなければ下書きのまま残る

## zip

名前は `<プラグインのフォルダ名>-<版番号>-<macos か windows>.zip`。

| OS | 中身 | 利用者が置く場所 |
| --- | --- | --- |
| macOS | `<表示名>.vst3` | `~/Library/Audio/Plug-Ins/VST3` |
| macOS | `<表示名>.component` | `~/Library/Audio/Plug-Ins/Components` |
| Windows | `<表示名>.vst3` | `C:\Program Files\Common Files\VST3` |

## 手元で試す

```bash
cmake --preset release -DSKP_VERSION=0.1.0
cmake --build --preset release
bash scripts/package.sh 0.1.0 macos dist
```

## 手元のプラグインフォルダに入れる

master にマージしたあと、`sync-main` スキルが `scripts/install-local.sh` を流し、master の Release ビルドを手元の Mac のプラグインフォルダに入れる(#13)。手で `bash scripts/install-local.sh` を流してもよい。

- **きっかけは `sync-main`。** 今の master が、前に入れたコミット(`build/local/.installed-commit`)と違えば、変更の中身は問わずビルドする(`build/local` を使い回すので、変更が小さければ短く済む)。`start-task` が着手時に `sync-main` を呼ぶときは入れない(`--no-install`)。そのとき取り込んだ分や、前に失敗した分は、次の `sync-main` で入る
- **GitHub Releases の zip ではなく、手元でビルドする。** `local` preset(Release。この Mac の CPU だけ向けで、universal binary にしない。版番号の patch は 0)
- **入れるのは全プラグイン(`plugins/_template` を除く)の VST3 だけ。** VST3 のターゲット(`skp_vst3`)だけをビルドする。置き場所は `~/Library/Audio/Plug-Ins/VST3`。AU は入れない。配布物と同じく ad-hoc で署名し直す
- **前に入れて、今回は作らないバンドルは消す。** 入れたバンドルの名前をメインの checkout の `build/.installed-bundles` に書いておき、メインの checkout で入れるときに、そこにあって今回のビルドに無いもの(worktree から入れた、PR で足した・名前を変えたプラグイン)を消す。worktree で入れるときは何も消さない(base より古いブランチは、master にあるプラグインを作らないことがあるため)。記録に無いバンドルには触れない
- **同じ名前のバンドルは置き換える。** 開発用ビルド(Debug)が入っていても Release で上書きする。Debug に戻すときは `dev` preset でビルドし直す。このリポジトリが作るバンドルにしか触れない
- **失敗したときは元のプラグインが残る。** 全プラグインのビルドと置き換えの用意が通ってから置き換え、置き換えの途中で失敗したら、置き換えたものを元に戻す。`sync-main` は終了コード 4 で知らせる(pull は済んでいる)。強制終了などで置き換えの途中で止まったときは、次に流したときに、退かしたままの元のバンドルを戻す
- **PR のビルドを DAW で試すときは、PR の worktree の中で、メインの checkout のスクリプトを流す**(`bash <メインの checkout>/scripts/install-local.sh`。ビルドするのは流したフォルダのソース。PR のブランチにあるスクリプトは古いことがある)。その PR のビルドが入る。DAW は流す前に終了し、流したあとで起動し直す(起動したままだと、読み込み済みの前のバンドルが使われ続けることがある)。このとき、メインの checkout の `build/local/.installed-commit` を消すので、次の `sync-main` で master のビルドに戻る。すぐ戻すときは、メインの checkout で `bash scripts/install-local.sh` を流す
- **同時には 1 つしか流さない。** メインの checkout の `build/.install-local.lock` で取り合いを防ぐ(worktree で流したときも同じロックを使う)。強制終了で残ったときは、ほかに流れていないことを確かめてから手で消す。ビルド中にメインの checkout が進んだら、入れずに止める
- macOS 以外では何もしない
