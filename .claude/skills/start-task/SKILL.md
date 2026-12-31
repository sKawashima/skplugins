---
name: start-task
description: タスク (Issue) に着手するときに、メインの checkout (master) を最新にし、この worktree を最新の origin/master に追従させる。作業を始める前、Issue を参照して自身を Assign したあとに使う
---

# start-task

古いローカルの master から作業を始めて、PR を出したあとで base との衝突や、すでに直っている問題の踏み直しが起きるのを防ぐ。作業を始める前に流す。

```bash
bash .claude/skills/start-task/start-task.sh
```

スクリプトがやること:

1. この worktree に未コミットの変更があれば**何もせずに止まる**
2. `sync-main` でメインの checkout(`git worktree list` の 1 行目)を `origin/master` に追従させる。着手時は `--no-install` を付けて、Release ビルドを手元のプラグインフォルダに入れない(入れるのは PR のマージ後の `sync-main`)
   - メインの checkout が master 以外にいる、または未コミットの変更があって `sync-main` が止まった(終了コード 3)ときは、メインには触れずに `git fetch origin master` だけをする
   - pull や fetch に失敗した(fast-forward できない、ネットワークなど)ときは止まる
3. この worktree を `origin/master` に追従させる
   - `origin/master` に無いコミットがまだ無ければ、`git merge --ff-only origin/master`。fast-forward できなければ止まる
   - すでにコミットがある(途中から再開したタスク)ときは**何もしない**。何コミット遅れているかだけを出す。base との衝突は、PR を出したあとに `review-pr` の「base との衝突」で解消する

メインの checkout で流したときは、`sync-main --no-install` だけを流す。

## 報告

スクリプトの出力をもとに、メインの checkout を更新したか(止まった場合はその理由)、worktree を追従させたか・取り込んだコミット・追従しなかった理由をユーザーに伝える。`STOP` で止まったときは、理由を伝えて、作業を始めてよいかをユーザーに確かめる。
