#!/usr/bin/env bash
# 手元の Mac で、全プラグインを Release でビルドし、VST3 を OS のプラグインフォルダ (~/Library/Audio/Plug-Ins/VST3) に入れる。
# master にマージしたあと、sync-main から呼ぶ (.claude/skills/sync-main)。手で流してもよい
#
#   bash scripts/install-local.sh
#
# local preset (この Mac の CPU だけ向けの Release) でビルドする。ひな形 (plugins/_template) は入れない。
# 同じ名前のバンドル (開発用の Debug を含む) は置き換える。このリポジトリが作るバンドルにしか触れない。
# 全プラグインのビルドと、置き換える前の用意が全部通ってから置き換えるので、失敗したときは元のプラグインが残る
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

cmake --preset local
cmake --build --preset local --parallel "$jobs"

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
	exit 0
fi

mkdir -p "$dest"
# 置き換える前に、全部をプラグインフォルダの中の一時的な名前へコピーして署名しておく。
# 同じボリュームの中なので、あとの置き換えは mv だけで済む
staged=()
cleanup() {
	[ "${#staged[@]}" -gt 0 ] || return 0
	for s in "${staged[@]}"; do rm -rf "$s"; done
}
trap cleanup EXIT
for bundle in "${bundles[@]}"; do
	name=$(basename "$bundle")
	stage="$dest/.$name.installing"
	rm -rf "$stage"
	staged+=("$stage")
	cp -R "$bundle" "$stage"
	# ビルドが出すバンドルは、署名が中身と合っていないことがある。配布物 (scripts/package.sh) と同じく ad-hoc で署名し直す
	codesign --force --sign - "$stage"
done

for bundle in "${bundles[@]}"; do
	name=$(basename "$bundle")
	rm -rf "${dest:?}/$name"
	mv "$dest/.$name.installing" "$dest/$name"
	echo "installed: $dest/$name"
done
echo "installed ${#bundles[@]} plugin(s) (Release, $(uname -m))"
