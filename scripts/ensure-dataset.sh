#!/usr/bin/env bash
# Generates DIR/doc-SIZE-sSEED.md and its four traces unless they exist *and* were produced by a
# generator with the same fingerprint as BENCH_BIN (review F4: no silent reuse of stale datasets).
# Usage: scripts/ensure-dataset.sh BENCH_BIN DIR SIZE SEED
set -euo pipefail
bin=$1 dir=$2 size=$3 seed=$4
tag="$size-s$seed"
stamp="$dir/.stamp-$tag"
want=$("$bin" fingerprint)
fresh=1
[[ -f "$stamp" && "$(cat "$stamp")" == "$want" ]] || fresh=0
for f in "doc-$tag.md" "$tag-typing.trace" "$tag-random.trace" "$tag-seek.trace" "$tag-mixed.trace"; do
  [[ -f "$dir/$f" ]] || fresh=0
done
if ((fresh == 0)); then
  "$bin" gen --out "$dir" --size "$size" --seed "$seed" >/dev/null
  echo "$want" > "$stamp"
fi
