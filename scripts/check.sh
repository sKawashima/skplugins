#!/usr/bin/env bash
# 手元の検証をまとめて流す (CI と同じ内容): configure → 全プラグインのビルド → 単体テスト。
# Release でビルドし、OS のプラグインフォルダには触れない
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

cmake --preset check
cmake --build --preset check --parallel "$jobs"
ctest --preset check
