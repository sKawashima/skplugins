#!/usr/bin/env bash
# 配布用にビルドしたプラグインを、プラグインごとに zip にまとめる。先に release preset でビルドしておく
#
#   bash scripts/package.sh <版番号> <OS の名前 (macos / windows)> [出力先のフォルダ (既定は dist)]
#
# zip の名前は <プラグインのフォルダ名>-<版番号>-<OS の名前>.zip。中身は VST3 と、macOS では AU。
# Standalone 版は入れない (UI の確認用のため)。ひな形 (plugins/_template) は配布しない
set -euo pipefail

[ $# -ge 2 ] || { sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
version=$1 os=$2
root=$(git rev-parse --show-toplevel)
cd "$root"
out=${3:-dist}
mkdir -p "$out"
out=$(cd "$out" && pwd)
build="$root/build/release"

count=0
for list in plugins/*/CMakeLists.txt; do
	[ -e "$list" ] || continue
	dir=$(basename "$(dirname "$list")")
	[ "$dir" = "_template" ] && continue

	stage=$(mktemp -d)
	found=0
	# <ターゲット名>_artefacts/Release/{VST3,AU}/ の下の、プラグインのバンドル
	for bundle in "$build/plugins/$dir"/*_artefacts/Release/VST3/*.vst3 "$build/plugins/$dir"/*_artefacts/Release/AU/*.component; do
		[ -e "$bundle" ] || continue
		cp -R "$bundle" "$stage/"
		# ビルドが出すバンドルは、署名が中身と合っていないことがある (AU は実行ファイルだけがリンカーに署名され、
		# バンドルとしては署名されていない)。配る形で、バンドルごとに ad-hoc で署名し直してそろえる
		if [ "$os" = "macos" ]; then
			codesign --force --sign - "$stage/$(basename "$bundle")"
		fi
		found=$((found + 1))
	done
	# ビルドが抜けたまま、中身の無い zip や VST3 だけの zip を公開しない
	expected=1
	[ "$os" = "macos" ] && expected=2
	if [ "$found" -ne "$expected" ]; then
		echo "ERROR: plugins/$dir の成果物が $found 個しか無い (期待は $expected 個)。release preset でビルドしたか確かめる" >&2
		exit 1
	fi

	zip="$out/$dir-$version-$os.zip"
	rm -f "$zip"
	if [ "$os" = "macos" ]; then
		# ditto は実行権限を保って zip にする。--norsrc で、拡張属性を入れた ._ のファイルを zip に混ぜない
		ditto -c -k --norsrc "$stage" "$zip"
	else
		(cd "$stage" && cmake -E tar cf "$zip" --format=zip -- *)
	fi
	rm -rf "$stage"
	echo "packaged: $zip"
	count=$((count + 1))
done

echo "packaged $count plugin(s)"
