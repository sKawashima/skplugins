---
name: sync-main
description: PR がマージされた後に、メインの checkout (master) を最新にする。PR のマージを確認したとき、またはユーザーに「マージした」と言われたときに使う
---

# sync-main

マージ後にメインの checkout(`git worktree list` の 1 行目。worktree ではなく元のリポジトリ)を `origin/master` に追従させる。

```bash
bash .claude/skills/sync-main/sync-main.sh
```

スクリプトがやること:

1. メインの checkout が master 以外のブランチにいる、または未コミットの変更がある場合は**何もせずに止まる**(ユーザーの作業を壊さない)。切り替えや stash はしない。このときの終了コードは 3(`start-task` がほかの失敗と区別するのに使う)
2. `git pull --ff-only origin master`。fast-forward できなければ止まる
3. 取り込んだ差分に `cmake/Dependencies.cmake`(依存の版)があれば、そのことを出力する。依存(`.deps/`)の新しい版は、次に configure したときに CMake が取ってくるので、このスクリプトはビルドも configure もしない

## 報告

スクリプトの出力をもとに、取り込んだコミット・依存の版が変わったか・止まった場合はその理由をユーザーに伝える。

マージ済みの worktree の片付けは `cleanup-worktrees` スキルで続けて行う。
