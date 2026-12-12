#!/usr/bin/env bash
# Experiment 001 benchmark runner (research/program.md, research/constraints.md).
# Each (impl, dataset, trace, cache) combination runs REPS times, one process per rep,
# and appends one row per rep to research/results.tsv.
#
#   scripts/benchmark.sh --quick   1 MiB, tuning seed 1, typing/random/seek, warm cache
#   scripts/benchmark.sh           quick set + 1 MiB cold + 100 MiB typing/seek warm + seek cold;
#                                  candidates other than flat also run doc-1g typing/seek and must pass
#                                  the 64 MiB peak-RSS gate (ADR-0003 §2, scripts/check-memory-gate.sh)
#   scripts/benchmark.sh --holdout held-out seed 9001 only (MKD-58): 1 MiB typing/random/seek/mixed,
#                                  100 MiB typing/seek/mixed, candidates also doc-1g typing/seek/mixed
#                                  plus the memory gate; experiment exp001-holdout. Run it only after
#                                  the decision rules are frozen (docs/specs/mkd-58-selection.md).
# Env: IMPLS (default "flat"), REPS (default 5), EXP (default exp001).
# The "mixed" trace is reserved for the held-out seed 9001 and runs only with --holdout.
set -euo pipefail
cd "$(dirname "$0")/.."

QUICK=0 HOLDOUT=0
case "${1:-}" in
  --quick) QUICK=1 ;;
  --holdout) HOLDOUT=1 ;;
  "") ;;
  *) echo "usage: $0 [--quick|--holdout]" >&2; exit 2 ;;
esac
IMPLS=${IMPLS:-flat}
REPS=${REPS:-5}
EXP=${EXP:-exp001}
((HOLDOUT)) && EXP=${EXP}-holdout
DS=benchmarks/datasets
BIN=build/markdow-bench
OUT=research/results.tsv

scripts/build.sh >/dev/null
scripts/check-results-header.sh "$BIN" "$OUT"  # never append rows under a different header
COMMIT=$(git rev-parse --short HEAD)
if [[ -n "$(git status --porcelain --untracked-files=no -- src benchmarks CMakeLists.txt)" ]]; then
  COMMIT="$COMMIT-dirty"
fi

ensure_dataset() {  # size seed — regenerates when the generator fingerprint changed
  scripts/ensure-dataset.sh "$BIN" "$DS" "$1" "$2"
}

bench() {  # size seed kind cache [impls]
  local size=$1 seed=$2 kind=$3 cache=$4 impls=${5:-$IMPLS} extra=()
  [[ $cache == cold ]] && extra=(--cold)
  for impl in $impls; do
    for ((rep = 1; rep <= REPS; rep++)); do
      "$BIN" run --impl "$impl" --doc "$DS/doc-$size-s$seed.md" --trace "$DS/$size-s$seed-$kind.trace" \
        --rep "$rep" --experiment "$EXP" --commit "$COMMIT" "${extra[@]}" >> "$OUT"
    done
    echo "  $impl $size $kind $cache: $REPS reps"
  done
}

CANDIDATES=$(tr ' ' '\n' <<<"$IMPLS" | grep -vx flat | tr '\n' ' ' || true)

if ((HOLDOUT)); then
  if [[ -z "${CANDIDATES// }" ]]; then  # the held-out verdict needs the doc-1g memory gate (MKD-58 gate 2 M2)
    echo "--holdout needs a candidate besides flat, e.g. IMPLS=\"flat piecetree\"" >&2
    exit 2
  fi
  S=9001
  ensure_dataset 1m $S
  for kind in typing random seek mixed; do bench 1m $S "$kind" warm; done
  ensure_dataset 100m $S
  for kind in typing seek mixed; do bench 100m $S "$kind" warm; done
  ensure_dataset 1g $S
  for kind in typing seek mixed; do bench 1g $S "$kind" warm "$CANDIDATES"; done
  scripts/check-memory-gate.sh "$OUT" "$COMMIT"
  echo "rows appended to $OUT"
  exit 0
fi

ensure_dataset 1m 1
for kind in typing random seek; do bench 1m 1 "$kind" warm; done
if ((QUICK == 0)); then
  bench 1m 1 typing cold
  ensure_dataset 100m 1
  for kind in typing seek; do bench 100m 1 "$kind" warm; done
  bench 100m 1 seek cold
  if [[ -n "${CANDIDATES// }" ]]; then  # flat is the reference and exempt from the gate
    ensure_dataset 1g 1
    for kind in typing seek; do bench 1g 1 "$kind" warm "$CANDIDATES"; done
    scripts/check-memory-gate.sh "$OUT" "$COMMIT"
  fi
fi
echo "rows appended to $OUT"
