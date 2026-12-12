#!/usr/bin/env bash
# Spec F5 (MKD-65): run CMD and require exit code CODE *and* a first output line (stdout and stderr
# merged) matching the extended regex REGEX. Prints PASS, or "FAIL: ..." and exits 1.
# Usage: tests/scripts/expect_exit.sh CODE REGEX CMD [ARGS...]
set -uo pipefail
want=$1 regex=$2
shift 2
out=$("$@" 2>&1)
got=$?
first=${out%%$'\n'*}
if [[ $got -ne $want ]]; then
  echo "FAIL: exit code $got, expected $want; first line: $first"
  exit 1
fi
if ! grep -Eq -- "$regex" <<<"$first"; then
  echo "FAIL: first line does not match /$regex/: $first"
  exit 1
fi
echo "PASS"
