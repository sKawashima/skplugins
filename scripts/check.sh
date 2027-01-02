#!/usr/bin/env bash
# 手元の検証をまとめて流す (CI と同じ内容): configure → 全プラグインのビルド → 単体テスト。
# CI は差分のあるプラグインだけをビルドするが、手元はいつも全部 (docs/architecture.md の「CI のビルド」)。
# Release でビルドし、OS のプラグインフォルダには触れない
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

# SKP_PLUGINS はキャッシュに残るので、空を渡して、前に絞った値が残っていても全部にする
cmake --preset check -DSKP_PLUGINS=
cmake --build --preset check --parallel "$jobs"
ctest --preset check
