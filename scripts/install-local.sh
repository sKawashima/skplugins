#!/usr/bin/env bash
# 手元の Mac で、全プラグインを Release でビルドし、VST3 を OS のプラグインフォルダ (~/Library/Audio/Plug-Ins/VST3) に入れる。
# master にマージしたあと、sync-main から呼ぶ (.claude/skills/sync-main)。手で流してもよい。
# マージ前の UI の確認では、PR の worktree の中で流して、その PR のビルドを入れる (.claude/skills/review-pr の「ユーザーの確認」)。
# ビルドするのは、流したフォルダ (カレントディレクトリ) の checkout。スクリプトの置き場所ではない
# master のビルドに戻すときは、メインの checkout で流す
#
#   bash scripts/install-local.sh
#
# local preset (この Mac の CPU だけ向けの Release) でビルドする。ひな形 (plugins/_template) は入れない。
# 同じ名前のバンドル (開発用の Debug を含む) は置き換える。このリポジトリが作るバンドルにしか触れない。
# 全プラグインのビルドと、置き換える前の用意が全部通ってから置き換える。置き換えの途中で失敗したら、置き換えたものを元に戻す。
# 入れ終わったら、入れたコミットを build/local/.installed-commit に書く (sync-main が、入れ損ねたコミットを見つけるのに使う)。
# 入れたバンドルの名前は、メインの checkout の build/.installed-bundles に書く。メインの checkout で入れるときに、そこにあって
# 今回は作らないバンドル (worktree から入れた、PR で足した・名前を変えたプラグイン) を消す
set -euo pipefail

if [ "$(uname -s)" != "Darwin" ]; then
	echo "SKIP: macOS 以外では入れない"
	exit 0
fi

root=$(git rev-parse --show-toplevel)
cd "$root"
build="$root/build/local"
dest="$HOME/Library/Audio/Plug-Ins/VST3"
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

# 同時に 2 つ流れると、同じプラグインフォルダの同じ一時的な名前を取り合うので、1 つずつにする。
# worktree で流したものとも取り合うので、ロックはメインの checkout (git worktree list の 1 行目) に置く。
# 強制終了などでロックが残ったときは、ほかに流れていないことを確かめてから、手でフォルダを消す
main=$(git worktree list --porcelain | sed -n '1s/^worktree //p')
mkdir -p "$main/build"
lock="$main/build/.install-local.lock"
if ! mkdir "$lock" 2>/dev/null; then
	echo "ERROR: ほかの install-local.sh が流れている ($lock があり、pid $(cat "$lock/pid" 2>/dev/null || echo 不明))。流れていなければ、そのフォルダを消してから流し直す" >&2
	exit 1
fi
echo $$ >"$lock/pid"

# 終わるとき (失敗・中断を含む): 置き換えの途中なら元に戻し、一時的なバンドルとロックを消す
staged=()
swapped=()
swapping=0
rollback() {
	local i name
	for ((i = ${#swapped[@]} - 1; i >= 0; i--)); do
		name=${swapped[i]}
		rm -rf "${dest:?}/$name"
		if [ -e "$dest/.$name.previous" ]; then
			mv "$dest/.$name.previous" "$dest/$name"
		fi
	done
}
on_exit() {
	if [ "$swapping" -eq 1 ]; then
		echo "置き換えの途中で終わった。置き換えたものを元に戻す" >&2
		rollback
	fi
	local s
	if [ "${#staged[@]}" -gt 0 ]; then
		for s in "${staged[@]}"; do rm -rf "$s"; done
	fi
	rm -rf "$lock"
}
trap on_exit EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# メインの checkout で入れるときは、前に入れたバンドルのうち、今回は作らないものを消す (前の実行が worktree から入れた、
# master に無いプラグインなど)。消すのは、このスクリプトが入れたと記録したものだけ。
# worktree で入れるときは何も消さず、記録に足すだけにする (base より古いブランチでは、master にあるプラグインを作らないため)。
# 置き換えが全部済んだあとに呼ぶ
manifest="$main/build/.installed-bundles"
finish_bundles() {
	local old new
	if [ "$root" != "$main" ]; then
		{
			[ -f "$manifest" ] && cat "$manifest"
			[ "$#" -gt 0 ] && printf '%s\n' "$@"
		} | sort -u >"$manifest.new"
		mv "$manifest.new" "$manifest"
		return
	fi
	if [ -f "$manifest" ]; then
		while IFS= read -r old; do
			# 記録が壊れていても、プラグインフォルダの外や VST3 以外には触れない
			case "$old" in */* | .* | '') continue ;; *.vst3) ;; *) continue ;; esac
			for new in "$@"; do
				[ "$old" = "$new" ] && continue 2
			done
			rm -rf "${dest:?}/$old"
			echo "removed: $dest/$old (今回のビルドに無い)"
		done <"$manifest"
	fi
	if [ "$#" -gt 0 ]; then printf '%s\n' "$@" >"$manifest"; else : >"$manifest"; fi
}

# 前の実行が置き換えの途中で強制終了したときに残った、退かした元のバンドルを元に戻す
for previous in "$dest"/.*.vst3.previous; do
	[ -e "$previous" ] || continue
	name=$(basename "$previous")
	name=${name#.}
	name=${name%.previous}
	if [ -e "$dest/$name" ]; then
		rm -rf "$previous"
	else
		mv "$previous" "$dest/$name"
		echo "前の実行で退かしたままだった $dest/$name を元に戻した"
	fi
done

# ビルドするコミット。ビルド中にメインの checkout が進んだら (ほかのセッションの pull など)、入れずに止める
commit=$(git rev-parse HEAD)

# 前のビルドの VST3 を消してからビルドする。表示名を変えたプラグインの古いバンドルが残ると、どれを入れるか決められない
rm -rf "$build"/plugins/*/*_artefacts/Release/VST3
cmake --preset local
# VST3 だけをビルドする (skp_vst3 は cmake/SkPlugin.cmake が作る、全プラグインの VST3 をまとめたターゲット)
cmake --build --preset local --parallel "$jobs" --target skp_vst3

# 入れるバンドルを集める。1 つでも欠けていれば、何も置き換えずに止める
bundles=()
for list in plugins/*/CMakeLists.txt; do
	[ -e "$list" ] || continue
	dir=$(basename "$(dirname "$list")")
	[ "$dir" = "_template" ] && continue
	found=()
	# <ターゲット名>_artefacts/Release/VST3/ の下の、プラグインのバンドル
	for bundle in "$build/plugins/$dir"/*_artefacts/Release/VST3/*.vst3; do
		[ -e "$bundle" ] && found+=("$bundle")
	done
	if [ "${#found[@]}" -ne 1 ]; then
		echo "ERROR: plugins/$dir の VST3 が ${#found[@]} 個ある (期待は 1 個)。何も置き換えていない" >&2
		exit 1
	fi
	bundles+=("${found[0]}")
done

if [ "${#bundles[@]}" -eq 0 ]; then
	echo "入れるプラグインが無い (plugins/_template のほかに無い)"
	finish_bundles
	echo "$commit" >"$build/.installed-commit"
	exit 0
fi

if [ "$(git rev-parse HEAD)" != "$commit" ]; then
	echo "ERROR: ビルド中に HEAD が ${commit:0:7} から $(git rev-parse --short HEAD) に変わった。何も置き換えていない。流し直す" >&2
	exit 1
fi

mkdir -p "$dest"
# 置き換える前に、全部をプラグインフォルダの中の一時的な名前へコピーして署名しておく。
# 同じボリュームの中なので、あとの置き換えは mv だけで済む
for bundle in "${bundles[@]}"; do
	name=$(basename "$bundle")
	stage="$dest/.$name.installing"
	rm -rf "$stage"
	staged+=("$stage")
	cp -R "$bundle" "$stage"
	# ビルドが出すバンドルは、署名が中身と合っていないことがある。配布物 (scripts/package.sh) と同じく ad-hoc で署名し直す
	codesign --force --sign - "$stage"
done

# worktree (PR のブランチなど) のビルドを入れるときは、メインの checkout の「入れたコミット」の記録を消す。
# プラグインフォルダが master のビルドではなくなるので、次の sync-main で master のビルドを入れ直させる
if [ "$root" != "$main" ]; then
	rm -f "$main/build/local/.installed-commit"
fi

# 置き換える。元のバンドルは .<名前>.previous に退かしておき、途中で失敗・中断したら、置き換えたものを全部元に戻す
swapping=1
for bundle in "${bundles[@]}"; do
	name=$(basename "$bundle")
	if [ -e "$dest/$name" ] && ! mv "$dest/$name" "$dest/.$name.previous"; then
		echo "ERROR: $dest/$name を退かせない" >&2
		exit 1
	fi
	swapped+=("$name")
	if ! mv "$dest/.$name.installing" "$dest/$name"; then
		echo "ERROR: $dest/$name に置けない" >&2
		exit 1
	fi
done
swapping=0
for name in "${swapped[@]}"; do
	rm -rf "$dest/.$name.previous"
	echo "installed: $dest/$name"
done
finish_bundles "${swapped[@]}"
echo "$commit" >"$build/.installed-commit"
echo "installed ${#bundles[@]} plugin(s) (Release, $(uname -m), ${commit:0:7})"
