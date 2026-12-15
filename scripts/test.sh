#!/usr/bin/env bash
# Required gate: host build, ctest, and the ADR-0002 core-neutrality check.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/build.sh
ctest --test-dir build --output-on-failure
scripts/check-neutrality.sh src/buffer src/editor src/markdown benchmarks/buffer
