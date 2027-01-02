#!/usr/bin/env bash
# 測定の道具の仮想環境を build/measure/venv に作る (手元用。CI では使わない)
set -euo pipefail
root=$(git rev-parse --show-toplevel)
venv="$root/build/measure/venv"
python3 -m venv "$venv"
"$venv/bin/pip" install -q -r "$root/tools/measure/requirements.txt"
echo "venv: $venv"
