#!/usr/bin/env bash
# Usage: check-results-header.sh BENCH TSV — run before appending rows (gate-2 m1 of MKD-68).
# Creates TSV with the bench header if it does not exist; otherwise its first line must equal the header.
set -euo pipefail
bench=$1 tsv=$2
header=$("$bench" header)
if [[ ! -e "$tsv" ]]; then
  printf '%s\n' "$header" > "$tsv"
  exit 0
fi
first=$(head -n1 "$tsv" | tr -d '\r')
if [[ "$first" != "$header" ]]; then
  echo "FAIL: $tsv header differs from '$bench header'; migrate it before appending rows"
  exit 1
fi
