#!/usr/bin/env bash
# ADR-0003 §2 absolute memory gate over a results.tsv file: every doc-1g row of a candidate other
# than the reference (flat) must have peak_rss_kib <= 65536 (64 MiB).
# Usage: scripts/check-memory-gate.sh FILE
set -euo pipefail
file=$1
awk -F'\t' -v limit=65536 -v ref=flat '
  NR == 1 {
    for (i = 1; i <= NF; i++) col[$i] = i
    if (!col["impl"] || !col["dataset"] || !col["peak_rss_kib"]) { print "FAIL: missing column"; bad = 2; exit }
    next
  }
  $col["dataset"] ~ /^doc-1g-/ && $col["impl"] != ref {
    checked++
    if ($col["peak_rss_kib"] + 0 > limit) {
      printf "FAIL: %s on %s rep %s peak_rss_kib=%s > %d\n", $col["impl"], $col["dataset"], $col["rep"], $col["peak_rss_kib"], limit
      bad = 1
    }
  }
  END {
    if (bad == 2) exit 2
    if (bad) exit 1
    printf "PASS: %d doc-1g candidate rows within %d KiB\n", checked, limit
  }' "$file"
