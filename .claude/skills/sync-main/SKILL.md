---
name: sync-main
description: PR がマージされた後に、メインの checkout (master) を最新にし、Release ビルドの VST3 を手元のプラグインフォルダに入れる。PR のマージを確認したとき、またはユーザーに「マージした」と言われたときに使う
---

# sync-main

マージ後にメインの checkout(`git worktree list` の 1 行目。worktree ではなく元のリポジトリ)を `origin/master` に追従させる。

```bash
bash .claude/skills/sync-main/sync-main.sh
```

Release ビルドを入れるとき(下の 4)は数分かかることがある(初回は JUCE からビルドする)。Bash の既定の時間切れで途中で止まらないよう、**Bash の `run_in_background: true` で起動し**、終わりの通知を待つ。

スクリプトがやること:

1. メインの checkout が master 以外のブランチにいる、または未コミットの変更がある場合は**何もせずに止まる**(ユーザーの作業を壊さない)。切り替えや stash はしない。このときの終了コードは 3(`start-task` がほかの失敗と区別するのに使う)
2. `git pull --ff-only origin master`。fast-forward できなければ止まる
3. 取り込んだ差分に `cmake/Dependencies.cmake`(依存の版)があれば、そのことを出力する。依存(`.deps/`)の新しい版は、次に configure したときに CMake が取ってくる
4. 今の master が、前に手元へ入れたコミット(`build/local/.installed-commit`)と違えば(どんな変更でも)、`scripts/install-local.sh` で全プラグインを Release でビルドし、VST3 を `~/Library/Audio/Plug-Ins/VST3` に入れる(macOS のみ。詳しくは `docs/release.md` の「手元のプラグインフォルダに入れる」)。同じならビルドしない。この実行で取り込んだかどうかでは決めないので、`start-task` が先に取り込んだ分や、前に失敗した分も入る
   - ビルドか置き換えに失敗したときは終了コード 4。pull は済んでいて、プラグインフォルダは元のまま(置き換えの途中で失敗したら、置き換えたものを元に戻す)
   - `--no-install` を付けると入れない(`start-task` が着手時に呼ぶとき)

## 報告

スクリプトの出力をもとに、取り込んだコミット・依存の版が変わったか・手元に入れたプラグイン(失敗したときはそのこと)・止まった場合はその理由をユーザーに伝える。終了コード 4 で終わっても、続けて `cleanup-worktrees` を流す

マージ済みの worktree の片付けは `cleanup-worktrees` スキルで続けて行う。
