#!/usr/bin/env bash
# ADR-0003 §2 absolute memory gate over a results.tsv file: every doc-1g row of a candidate other
# than the reference (flat) must have a positive peak_rss_kib <= 65536 (64 MiB). With COMMIT, only
# that commit's rows are checked, so an old over-budget row cannot fail a new run. No candidate rows
# at all is a failure: the script only runs after candidates were benchmarked.
# Usage: scripts/check-memory-gate.sh FILE [COMMIT]
set -euo pipefail
file=$1 commit=${2:-}
awk -F'\t' -v limit=65536 -v ref=flat -v commit="$commit" '
  { sub(/\r$/, "") }
  NR == 1 {
    for (i = 1; i <= NF; i++) col[$i] = i
    if (!col["impl"] || !col["dataset"] || !col["peak_rss_kib"] || !col["commit"]) { print "FAIL: missing column"; bad = 2; exit }
    next
  }
  $col["dataset"] ~ /^doc-1g-/ && $col["impl"] != ref && (commit == "" || $col["commit"] == commit) {
    checked++
    rss = $col["peak_rss_kib"]
    if (rss !~ /^[1-9][0-9]*$/) {
      printf "FAIL: %s on %s rep %s has no valid peak_rss_kib (%s)\n", $col["impl"], $col["dataset"], $col["rep"], rss
      bad = 1
    } else if (rss + 0 > limit) {
      printf "FAIL: %s on %s rep %s peak_rss_kib=%s > %d\n", $col["impl"], $col["dataset"], $col["rep"], rss, limit
      bad = 1
    }
  }
  END {
    if (bad == 2) exit 2
    if (bad) exit 1
    if (!checked) { print "FAIL: no doc-1g candidate rows" (commit == "" ? "" : " for commit " commit); exit 1 }
    printf "PASS: %d doc-1g candidate rows within %d KiB\n", checked, limit
  }' "$file"
