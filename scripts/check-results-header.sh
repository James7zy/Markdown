#!/usr/bin/env bash
# Usage: check-results-header.sh BENCH TSV — run before appending rows (gate-2 m1 of MKD-68).
# Creates TSV with the bench header if it does not exist; otherwise its first line must equal the header.
set -euo pipefail
bench=$1 tsv=$2
echo "FAIL: not implemented"; exit 1
