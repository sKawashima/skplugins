#!/usr/bin/env bash
# マージ後にメインの checkout (master) を origin/master に追従させる。使い方は SKILL.md
set -euo pipefail

# パスに空白が入っていても切れないよう、先頭の "worktree " だけを取り除く
main=$(git worktree list --porcelain | awk 'NR == 1 { print substr($0, 10) }')
cd "$main"
echo "main checkout: $main"

branch=$(git branch --show-current)
if [ "$branch" != "master" ]; then
	echo "STOP: メインの checkout が master ではなく '$branch' にいる。切り替えはしない"
	exit 1
fi
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "STOP: メインの checkout に未コミットの変更がある"
	git status --short --untracked-files=no
	exit 1
fi

before=$(git rev-parse HEAD)
git pull --ff-only --quiet origin master
after=$(git rev-parse HEAD)

if [ "$before" = "$after" ]; then
	echo "already up to date: $(git log -1 --oneline)"
	exit 0
fi

echo "pulled:"
git log --oneline "$before..$after"

# 依存 (.deps/) は、CMake が configure のときに新しい版を取ってくる。ここでは変わったことだけを知らせる
if git diff --name-only "$before" "$after" | grep -qx "cmake/Dependencies.cmake"; then
	echo "note: cmake/Dependencies.cmake が変わった。次の configure で、新しい版の依存が .deps/ に取り込まれる"
fi
