#!/usr/bin/env bash
# Run the actual file fixtures twice under one temp parent. Never touch the caller's fixtures.
set -euo pipefail
unit=$(realpath "$1")
work=$(realpath "$(mktemp -d)")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work/共享临时目录"
mkdir -p "$TMPDIR/markdow-save-replace"
printf 'keep file' > "$TMPDIR/markdow-unit-match"
printf 'keep directory' > "$TMPDIR/markdow-save-replace/keep"
printf 'keep trace' > "$TMPDIR/trace_golden.trace"
printf 'keep trace' > "$TMPDIR/trace_det_a.trace"
cp -R "$TMPDIR" "$work/before"

cd "$TMPDIR"
"$unit" > "$work/first.log" 2>&1 & first=$!
"$unit" > "$work/second.log" 2>&1 & second=$!
failed=0
wait "$first" || failed=1
wait "$second" || failed=1
for log in "$work/first.log" "$work/second.log"; do
  grep -Fxq '[PASS] file_source_matches_bytes' "$log" || failed=1
  grep -Fxq '[PASS] save_replaces_and_handles_multiple_chunks' "$log" || failed=1
  grep -Fxq '[PASS] trace_golden_hashes_64k_seed1' "$log" || failed=1
  grep -E '^[1-9][0-9]* tests, 0 failed$' "$log" || failed=1
  if ((failed)); then cat "$log"; fi
done
diff -qr "$work/before" "$TMPDIR" || failed=1
exit "$failed"
