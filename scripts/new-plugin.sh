#!/usr/bin/env bash
# plugins/_template を複製して新しいプラグインを作る
#
#   bash scripts/new-plugin.sh <フォルダ名> <クラス名の接頭辞> <PLUGIN_CODE> "<表示名>"
#   例: bash scripts/new-plugin.sh tape-delay TapeDelay Tpdl "Tape Delay"
#
#   フォルダ名         plugins/ の下のフォルダ。小文字・数字・ハイフン
#   クラス名の接頭辞   CMake のターゲット名と C++ のクラス名に使う。英字で始まる英数字 (TapeDelay → TapeDelayProcessor)
#   PLUGIN_CODE        4 文字の英字で、大文字はちょうど 1 つ (AU の制約)。ほかのプラグインと重ならないこと
#   表示名             DAW に出る名前
set -euo pipefail
# UTF-8 のロケールでは、macOS の bash 3.2 の [A-Z] が小文字にも当たり、大文字の数を数えられない
export LC_ALL=C

usage() {
	sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'
	exit 1
}
[ $# -eq 4 ] || usage
dir=$1 class=$2 code=$3 name=$4

root=$(git rev-parse --show-toplevel)
cd "$root"

[[ $dir =~ ^[a-z][a-z0-9-]*$ ]] || { echo "ERROR: フォルダ名は小文字・数字・ハイフン: $dir"; exit 1; }
[[ $class =~ ^[A-Za-z][A-Za-z0-9]*$ ]] || { echo "ERROR: クラス名の接頭辞は英字で始まる英数字: $class"; exit 1; }
[[ $code =~ ^[A-Za-z]{4}$ ]] || { echo "ERROR: PLUGIN_CODE は英字 4 文字: $code"; exit 1; }
upper=${code//[^A-Z]/}
[ ${#upper} -eq 1 ] || { echo "ERROR: PLUGIN_CODE の大文字はちょうど 1 つ: $code"; exit 1; }
# 表示名は、出力するファイルの名前と CMake の引数になる。パスの区切り・CMake のリストの区切り・変数の展開になる文字は使えない
[[ -n $name && $name != *['"\&|/:;$`']* && $name != *$'\n'* ]] || { echo "ERROR: 表示名は空にできず、\" \\ & | / : ; \$ \` と改行は使えない"; exit 1; }
[ ! -e "plugins/$dir" ] || { echo "ERROR: plugins/$dir はすでにある"; exit 1; }

# PLUGIN_CODE とターゲット名は、ほかのプラグインと重ならないこと (大文字小文字の違いだけも不可。Bundle ID が小文字になるため)
for list in plugins/*/CMakeLists.txt; do
	if grep -qiE "^[[:space:]]*PLUGIN_CODE[[:space:]]+$code[[:space:]]*$" "$list"; then
		echo "ERROR: PLUGIN_CODE $code は $list が使っている"; exit 1
	fi
	if grep -qiE "^skp_add_plugin\($class[[:space:]]*$" "$list"; then
		echo "ERROR: ターゲット名 $class は $list が使っている"; exit 1
	fi
done

cp -R plugins/_template "plugins/$dir"
find "plugins/$dir" -type f | while IFS= read -r f; do
	# 表示名は最後に置き換える (表示名に SkTemplate が入っていても、クラス名の置き換えに巻き込まれない)
	sed -e "s|SkTemplate|$class|g" -e "s|PLUGIN_CODE Tmpl|PLUGIN_CODE $code|" -e "s|Sk Template|$name|g" "$f" >"$f.tmp"
	mv "$f.tmp" "$f"
done
# ひな形であることの説明は、複製した先では消す
sed -e '/^# 新しいプラグインのひな形/d' -e '/^# ひな形自身も毎回ビルドして/d' "plugins/$dir/CMakeLists.txt" >"plugins/$dir/CMakeLists.txt.tmp"
mv "plugins/$dir/CMakeLists.txt.tmp" "plugins/$dir/CMakeLists.txt"

echo "created: plugins/$dir (ターゲット $class / PLUGIN_CODE $code / 表示名 \"$name\")"
echo "次: bash scripts/check.sh でビルドを確かめる"
