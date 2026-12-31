#!/usr/bin/env bash
# タスクの開始時に、master を最新にして、この worktree をそこに追従させる。使い方は SKILL.md
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
top=$(git rev-parse --show-toplevel)
# パスに空白が入っていても切れないよう、先頭の "worktree " だけを取り除く
main=$(git worktree list --porcelain | awk 'NR == 1 { print substr($0, 10) }')

if [ "$(cd "$top" && pwd -P)" = "$(cd "$main" && pwd -P)" ]; then
	echo "メインの checkout で実行している。sync-main だけを流す"
	exec bash "$here/../sync-main/sync-main.sh" --no-install
fi

echo "worktree: $top"
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "STOP: worktree に未コミットの変更がある。追従しない"
	git status --short --untracked-files=no
	exit 1
fi

# 1. メインの checkout を sync-main で更新する。
#    メインが master 以外にいる・未コミットの変更がある (終了コード 3) ときは、メインには触れずに fetch だけする。
#    着手時は、取り込んだ master を手元のプラグインフォルダに入れない (--no-install。入れるのはマージ後の sync-main)
set +e
bash "$here/../sync-main/sync-main.sh" --no-install
status=$?
set -e
case "$status" in
0) ;;
3)
	echo "メインの checkout は更新しない。origin/master を fetch して、そこに追従する"
	if ! git fetch --quiet origin master; then
		echo "STOP: origin/master の fetch に失敗した"
		exit 1
	fi
	;;
*)
	echo "STOP: sync-main が失敗した (終了コード $status)"
	exit 1
	;;
esac

# 2. この worktree を origin/master に追従させる。
#    sync-main の git pull origin master でも、origin/master は更新されている
ahead=$(git rev-list --count origin/master..HEAD)
behind=$(git rev-list --count HEAD..origin/master)

if [ "$ahead" -gt 0 ]; then
	echo "SKIP: この worktree には origin/master に無いコミットが $ahead 個ある。追従しない (origin/master から $behind コミット遅れている)"
	exit 0
fi
if [ "$behind" -eq 0 ]; then
	echo "worktree は origin/master と同じ: $(git log -1 --oneline)"
	exit 0
fi

before=$(git rev-parse HEAD)
if ! git merge --ff-only --quiet origin/master; then
	echo "STOP: origin/master に fast-forward できない"
	exit 1
fi
echo "worktree を origin/master に追従させた:"
git log --oneline "$before..HEAD"
