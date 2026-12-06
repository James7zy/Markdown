#!/usr/bin/env bash
# Required gate: host build, ctest, and the ADR-0002 core-neutrality check.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/build.sh
ctest --test-dir build --output-on-failure
# L2 code must not include OS or ISA headers (ADR-0002, spec A7).
if grep -rnE '#include *<(windows\.h|unistd\.h|sys/|fcntl\.h|immintrin\.h|arm_neon\.h)' \
     src/buffer benchmarks/buffer --exclude=main.cpp; then
  echo "FAIL: OS/ISA header in neutral core" >&2
  exit 1
fi
echo "neutrality check: PASS"
