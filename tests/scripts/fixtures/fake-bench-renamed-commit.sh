#!/usr/bin/env bash
# A bench whose header names the commit column "sha": check_results_tsv.sh run must reject it (gate-2 M1).
real=$MARKDOW_REAL_BENCH
case $1 in
  header) "$real" header | sed 's/\tcommit\t/\tsha\t/' ;;
  *) "$real" "$@" ;;
esac
