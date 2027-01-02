#!/usr/bin/env bash
# 書き出しと比較の道具の仮想環境を build/shime-comp-tools/venv に作る (手元の Mac 用。CI では使わない)
set -euo pipefail
root=$(git rev-parse --show-toplevel)
venv="$root/build/shime-comp-tools/venv"
python3 -m venv "$venv"
"$venv/bin/pip" install -q -r "$root/plugins/shime-comp/tools/requirements.txt"
echo "venv: $venv"
