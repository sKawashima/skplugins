#!/usr/bin/env bash
# マージ済み / 使っていない worktree と、消えた worktree の残骸を片付ける。使い方と条件は SKILL.md
# --dry-run で、消すものと残すものを表示するだけにする
set -euo pipefail

dry_run=false
[ "${1:-}" = "--dry-run" ] && dry_run=true

# パスに空白が入っていても切れないよう、先頭の "worktree " だけを取り除く
main=$(git worktree list --porcelain | awk 'NR == 1 { print substr($0, 10) }')
current=$(git rev-parse --show-toplevel)
cd "$main"
git fetch --prune --quiet origin

# cwd が dir の中にあるプロセスの PID (dir 自身を含む)
pids_in() {
	# UTF-8 でないロケールでは、lsof がパスの ASCII でない文字を \\xNN と書き出し、日本語などの入ったパスと一致しなくなる
	LC_ALL=en_US.UTF-8 lsof -a -d cwd -F pn 2>/dev/null | awk -v dir="$1" '
		/^p/ { pid = substr($0, 2) }
		/^n/ { path = substr($0, 2); if (path == dir || index(path, dir "/") == 1) print pid }
	' | sort -u
}

run() {
	if $dry_run; then echo "  (dry-run) $*"; else "$@"; fi
}

echo "== worktree"
registered=$(git worktree list --porcelain | awk '/^worktree / { print substr($0, 10) }')
while IFS= read -r path; do
	[ "$path" = "$main" ] && continue
	branch=$(git worktree list --porcelain | awk -v p="$path" '
		/^worktree / { cur = substr($0, 10) }
		/^branch / && cur == p { sub("refs/heads/", "", $2); print $2 }
	')
	label="$path [${branch:-detached}]"

	if [ "$path" = "$current" ]; then
		echo "keep: $label — このセッションの worktree"
		continue
	fi
	if [ ! -d "$path" ]; then
		echo "prune: $label — フォルダが無い"
		continue
	fi
	pids=$(pids_in "$path")
	if [ -n "$pids" ]; then
		echo "keep: $label — 中でプロセスが動いている: $(echo $pids | tr '\n' ' ')"
		continue
	fi
	if [ -n "$(git -C "$path" status --porcelain)" ]; then
		echo "keep: $label — 未コミットの変更がある"
		continue
	fi
	if [ -z "$branch" ]; then
		echo "keep: $label — detached HEAD"
		continue
	fi
	unpushed=$(git rev-list --count "$branch" --not --remotes)
	if [ "$unpushed" != "0" ]; then
		echo "keep: $label — push していないコミットが $unpushed 件ある"
		continue
	fi

	reason=""
	# 同じ名前のブランチを使い回していることがあるので、今の先端で出した PR だけを見る
	tip=$(git rev-parse "$branch")
	if git merge-base --is-ancestor "$branch" origin/master; then
		if [ "$(git rev-list --count "origin/master..$branch")" = "0" ] &&
			[ -z "$(gh pr list --head "$branch" --state merged --json headRefOid --jq ".[] | select(.headRefOid == \"$tip\") | .headRefOid" 2>/dev/null)" ]; then
			reason="master から進んでいない (使っていない)"
		else
			reason="master にマージ済み"
		fi
	elif [ -n "$(gh pr list --head "$branch" --state merged --json headRefOid --jq ".[] | select(.headRefOid == \"$tip\") | .headRefOid" 2>/dev/null)" ]; then
		reason="PR がマージ済み"
	fi
	if [ -z "$reason" ]; then
		echo "keep: $label — マージされていない"
		continue
	fi

	# lock されている、後から ignore されていないファイルが増えたなどで消せないときは、残して次へ進む
	if ! run git worktree remove "$path"; then
		echo "keep: $label — git worktree remove に失敗した"
		continue
	fi
	echo "remove: $label — $reason"
	run git branch -D "$branch"
done <<<"$registered"
run git worktree prune

# git worktree として登録されていないフォルダ (消えた worktree の残骸)。
# 古いビルドなどが cwd を握ったまま動き続け、フォルダを作り直していることがある
echo "== 残骸 (.worktrees 配下の未登録フォルダ)"
registered=$(git worktree list --porcelain | awk '/^worktree / { print substr($0, 10) }')
found=false
for dir in "$main"/.worktrees/*/*/; do
	[ -d "$dir" ] || continue
	dir=${dir%/}
	# .worktrees か、その直下か、候補自身がシンボリックリンクなら、リンク先 (リポジトリの外) を消してしまうので触らない
	if [ -L "$main/.worktrees" ] || [ -L "$(dirname "$dir")" ] || [ -L "$dir" ]; then
		found=true
		echo "keep: $dir — シンボリックリンクを通っている"
		continue
	fi
	grep -qxF "$dir" <<<"$registered" && continue
	# 登録済みの worktree の中 (worktree が .worktrees の 1 階層目にある) や、worktree を中に持つフォルダ
	# (worktree が 3 階層目より深くにある) は、残骸ではない
	related=false
	while IFS= read -r wt; do
		[ "$wt" = "$main" ] && continue
		case "$dir/" in "$wt"/*) related=true ;; esac
		case "$wt/" in "$dir"/*) related=true ;; esac
	done <<<"$registered"
	$related && continue
	found=true
	# 手で置いた別のリポジトリかもしれないので消さない
	if [ -e "$dir/.git" ]; then
		echo "keep: $dir — 未登録だが .git がある (別のリポジトリの可能性)"
		continue
	fi
	pids=$(pids_in "$dir")
	if [ -n "$pids" ]; then
		for pid in $pids; do
			echo "stop: pid $pid ($(ps -o comm= -p "$pid" 2>/dev/null || true)) — cwd が $dir"
		done
		# 一覧を取ってから kill するまでに終わったプロセスがあっても止まらない (下の再確認で判断する)
		run kill -TERM $pids || true
		if ! $dry_run; then
			for _ in 1 2 3 4 5 6 7 8 9 10; do
				[ -z "$(pids_in "$dir")" ] && break
				sleep 1
			done
			left=$(pids_in "$dir")
			if [ -n "$left" ]; then
				echo "keep: $dir — SIGTERM で止まらないプロセスがある: $(echo $left | tr '\n' ' ')"
				continue
			fi
		fi
	fi
	echo "remove: $dir"
	run rm -rf "$dir"
done
$found || echo "なし"
