#!/usr/bin/env bash
# 2 つのコミットの差分から、CI (.github/workflows/ci.yml の check) でビルド・テストするプラグインを決める
#
#   bash scripts/changed-plugins.sh <base> <head>
#
# 標準出力に 1 行だけ出す:
#   all                  全プラグイン (共通部分が変わった、または base を読めない)
#   <フォルダ名>;...     plugins/ の下で変わったプラグインだけ (_template も同じ扱い)
#   (空行)               プラグインにも共通部分にも関わらない変更だけ (docs/ など)。ビルドしない
#
# 共通部分: libs/・cmake/・ルートの CMakeLists.txt・CMakePresets.json・.github/workflows/ci.yml・version.txt・この
# スクリプト。全プラグインが skp_add_plugin で libs/ をリンクするので、どれが変わっても全プラグインに効きうる
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

[ $# -eq 2 ] || { echo "使い方: bash scripts/changed-plugins.sh <base> <head>" >&2; exit 2; }
base=$1
head=$2

# base が無い (ブランチを作った push の before は 0 が並ぶ) か、履歴に無い (force push で消えた) ときは全部にする
if [[ $base =~ ^0+$ ]] || ! git cat-file -e "${base}^{commit}" 2>/dev/null; then
	echo "base (${base}) を読めないので、全プラグインをビルドする" >&2
	echo all
	exit 0
fi

plugins=()
# --no-renames: 移したファイルは、移す前と後の両方のパスを出す (後だけだと、libs/ から移したときに見落とす)。
# -z: 日本語などのパスを "..." で囲んだエスケープにせず、そのまま出す (core.quotePath の設定によらない)
while IFS= read -r -d '' file; do
	case $file in
		libs/* | cmake/* | CMakeLists.txt | CMakePresets.json | .github/workflows/ci.yml | version.txt | scripts/changed-plugins.sh)
			echo "共通部分が変わった (${file}) ので、全プラグインをビルドする" >&2
			echo all
			exit 0
			;;
		plugins/*/*)
			name=${file#plugins/}
			name=${name%%/*}
			# 消したプラグインはビルドできないので除く
			[ -f "plugins/${name}/CMakeLists.txt" ] || continue
			[[ " ${plugins[*]-} " == *" ${name} "* ]] || plugins+=("$name")
			;;
	esac
done < <(git diff --name-only --no-renames -z "$base" "$head")

if [ ${#plugins[@]} -eq 0 ]; then
	echo "プラグインにも共通部分にも関わらない変更だけなので、ビルドしない" >&2
	echo
	exit 0
fi

echo "差分のあるプラグイン: ${plugins[*]}" >&2
(
	IFS=';'
	echo "${plugins[*]}"
)
