#!/usr/bin/env bash
# Release cross build of Windows x86-64 into build-win/ (spec MKD-47 W2).
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/windows-env.sh
command -v x86_64-w64-mingw32-g++-posix >/dev/null || { echo "FAIL: MinGW-w64 not found; run scripts/bootstrap-toolchain.sh"; exit 2; }
cmake --no-warn-unused-cli -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake >/dev/null
cmake --build build-win
