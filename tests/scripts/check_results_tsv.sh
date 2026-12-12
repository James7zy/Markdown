#!/usr/bin/env bash
# Spec MKD-68 C6-C8. Prints PASS or "FAIL: ..." as its first line.
#   check_results_tsv.sh header  BENCH TSV   code header == first line of TSV
#   check_results_tsv.sh columns BENCH TSV   every TSV line has as many fields as the header
#   check_results_tsv.sh run     BENCH FXDIR a real 64 KiB run emits one complete row
set -uo pipefail
mode=$1 bench=$2 arg=$3
header=$("$bench" header) || { echo "FAIL: '$bench header' exited non-zero"; exit 1; }
ncol=$(awk -F'\t' '{print NF}' <<<"$header")
case $mode in
  header)
    first=$(head -n1 "$arg" | tr -d '\r')
    [[ "$first" == "$header" ]] && echo "PASS: header matches ($ncol columns)" ||
      { echo "FAIL: header differs"; diff <(tr '\t' '\n' <<<"$header") <(tr '\t' '\n' <<<"$first"); exit 1; }
    ;;
  columns)
    awk -F'\t' -v n="$ncol" '{ sub(/\r$/, "") } NF != n { printf "FAIL: line %d has %d fields, header has %d\n", NR, NF, n; bad = 1; exit }
      END { if (!bad) printf "PASS: %d lines with %d fields\n", NR, n; exit bad }' "$arg"
    ;;
  run)
    row=$("$bench" run --impl flat --doc "$arg/doc-64k-s1.md" --trace "$arg/64k-s1-typing.trace" \
      --rep 1 --experiment ctest --commit 0000000) || { echo "FAIL: run exited non-zero"; exit 1; }
    lines=$(printf '%s\n' "$row" | wc -l)
    [[ $lines == 1 ]] || { echo "FAIL: run printed $lines lines"; exit 1; }
    tmp=$(mktemp)
    printf '%s\n%s\n' "$header" "$row" > "$tmp"
    why=$(awk -F'\t' -v n="$ncol" 'NR == 1 { for (i = 1; i <= NF; i++) col[$i] = i; next }
      NF != n { printf "row has %d fields, header has %d", NF, n; exit }
      $col["peak_working_set_kib"] != "na" || $col["private_usage_kib"] != "na" { print "Windows memory columns not na on posix"; exit }
      $col["peak_rss_kib"] !~ /^[1-9][0-9]*$/ { print "peak_rss_kib not positive"; exit }' "$tmp")
    if [[ -z "$why" ]]; then
      # The memory gate must read this row: relabel it as a doc-1g candidate with a tiny peak (this checks
      # the format, not the memory use of a 64 KiB run) and expect the gate to pass.
      awk -F'\t' 'BEGIN { OFS = "\t" } NR == 1 { for (i = 1; i <= NF; i++) col[$i] = i; print; next }
        { $col["impl"] = "ctestcand"; $col["dataset"] = "doc-1g-s1"; $col["peak_rss_kib"] = 1; print }' "$tmp" > "$tmp.gate"
      gate_out=$("$(dirname "$0")/../../scripts/check-memory-gate.sh" "$tmp.gate" 2>&1) && gate_rc=0 || gate_rc=$?
      ((gate_rc == 0)) || why="memory gate cannot read the row: $gate_out"
    fi
    rm -f "$tmp" "$tmp.gate"
    [[ -z "$why" ]] || { echo "FAIL: $why"; exit 1; }
    echo "PASS: run row has $ncol fields and the memory gate reads it"
    ;;
  *) echo "FAIL: unknown mode $mode"; exit 2 ;;
esac
