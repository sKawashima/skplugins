#!/usr/bin/env bash
# マージ後にメインの checkout (master) を origin/master に追従させる。使い方は SKILL.md
set -euo pipefail

# --no-install: 取り込んだあとに、Release ビルドを手元のプラグインフォルダへ入れない (start-task から呼ぶとき)
install=1
for arg in "$@"; do
	case "$arg" in
	--no-install) install=0 ;;
	*)
		echo "unknown argument: $arg" >&2
		exit 1
		;;
	esac
done

# パスに空白が入っていても切れないよう、先頭の "worktree " だけを取り除く
main=$(git worktree list --porcelain | awk 'NR == 1 { print substr($0, 10) }')
cd "$main"
echo "main checkout: $main"

branch=$(git branch --show-current)
if [ "$branch" != "master" ]; then
	echo "STOP: メインの checkout が master ではなく '$branch' にいる。切り替えはしない"
	exit 3
fi
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
	echo "STOP: メインの checkout に未コミットの変更がある"
	git status --short --untracked-files=no
	exit 3
fi

before=$(git rev-parse HEAD)
git pull --ff-only --quiet origin master
after=$(git rev-parse HEAD)

if [ "$before" = "$after" ]; then
	echo "already up to date: $(git log -1 --oneline)"
else
	echo "pulled:"
	git log --oneline "$before..$after"

	# 依存 (.deps/) は、CMake が configure のときに新しい版を取ってくる。ここでは変わったことだけを知らせる
	if git diff --name-only "$before" "$after" | grep -qx "cmake/Dependencies.cmake"; then
		echo "note: cmake/Dependencies.cmake が変わった。次の configure で、新しい版の依存が .deps/ に取り込まれる"
	fi
fi

# master を Release でビルドし、VST3 を手元のプラグインフォルダに入れる。
# 入れたコミット (build/local/.installed-commit) が今の master と違うときに入れる。この実行で取り込んだかどうかでは決めない
# (start-task --no-install が先に取り込んだ分や、前に失敗した分も入れるため)。
# pull は済んでいるので、失敗しても終了コード 4 で知らせるだけにする (失敗したときは元のプラグインが残る)
installed=$(cat "$main/build/local/.installed-commit" 2>/dev/null || true)
if [ "$install" -eq 1 ] && [ "$installed" != "$after" ]; then
	echo "Release ビルドを手元のプラグインフォルダに入れる (scripts/install-local.sh)"
	if ! bash "$main/scripts/install-local.sh"; then
		echo "FAILED: Release ビルドを手元に入れられなかった。プラグインフォルダは元のまま"
		exit 4
	fi
fi
