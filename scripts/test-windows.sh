#!/usr/bin/env bash
# Windows x86-64 functional smoke under Wine (spec MKD-47 W2-W5). Not a performance measurement (ADR-0001).
# Prints PASS as its last line only when every step passed; any failure prints "FAIL: ..." and exits 1.
set -uo pipefail
cd "$(dirname "$0")/.."
scripts/build-windows.sh >/dev/null || { echo "FAIL: cross build"; exit 1; }
scripts/build.sh >/dev/null || { echo "FAIL: host build"; exit 1; }
source scripts/windows-env.sh
fail() { echo "FAIL: $*"; exit 1; }
wine_run() { "$WINE" "$@"; }
echo "toolchain: $(x86_64-w64-mingw32-g++-posix --version | head -n1)"
echo "wine: $("$WINE" --version 2>/dev/null)"
W=build-win

# W2: only system DLLs are imported.
for exe in "$W/markdow-bench.exe" "$W/markdow-unit.exe"; do
  file "$exe" | grep -q "PE32+ executable (console) x86-64" || fail "$exe is not a PE32+ x86-64 console executable"
  bad=$(x86_64-w64-mingw32-objdump -p "$exe" | awk '/DLL Name:/ {print $3}' |
    grep -viE '^(kernel32|msvcrt|advapi32|user32|gdi32|shell32|ole32|oleaut32|comdlg32|imm32|psapi|ntdll|api-ms-win-[a-z0-9-]+)\.dll$' || true)
  [[ -z "$bad" ]] || fail "$exe imports non-system DLLs: $bad"
done
echo "imports: system DLLs only"

# W3: unit tests, judged by exit code and the summary line.
out=$(wine_run "$W/markdow-unit.exe" 2>&1); rc=$?
out=$(tr -d '\r' <<<"$out")
summary=$(grep -E '^[0-9]+ tests, [0-9]+ failed' <<<"$out" | tail -n1)
grep '^\[FAIL\]' <<<"$out"
[[ $rc == 0 && "$summary" =~ ^[1-9][0-9]*\ tests,\ 0\ failed$ ]] || fail "markdow-unit.exe rc=$rc summary='$summary'"
echo "unit: $summary"
wine_run "$W/markdow-replace-allocation.exe" || fail "replacement allocation faults"
wine_run "$W/markdow-source-runs-allocation.exe" || fail "source run allocation faults"

# W4: same generator output as the host; the gate passes and catches a planted fault.
host_fp=$(build/markdow-bench fingerprint)
win_fp=$(wine_run "$W/markdow-bench.exe" fingerprint 2>/dev/null | tr -d '\r')
[[ "$host_fp" == "$win_fp" ]] || fail "fingerprint differs: host $host_fp windows $win_fp"
fx=$(mktemp -d)
trap 'rm -rf "$fx"' EXIT
build/markdow-bench gen --out "$fx" --size 64k --seed 1 >/dev/null || fail "host gen"
impls="flat piecetree"  # every registered TextBuffer implementation
for impl in $impls; do
  for kind in typing random seek mixed; do
    line=$(wine_run "$W/markdow-bench.exe" check --impl "$impl" --doc "$fx/doc-64k-s1.md" --trace "$fx/64k-s1-$kind.trace" 2>&1 | tr -d '\r' | head -n1)
    [[ "$line" == "PASS $impl $kind"* ]] || fail "check $impl $kind: $line"
  done
done
out=$(wine_run "$W/markdow-bench.exe" check --impl flat --doc "$fx/doc-64k-s1.md" --trace "$fx/64k-s1-random.trace" --fault drop-edit:10 2>&1); rc=$?
[[ $rc == 1 && "$(head -n1 <<<"$out" | tr -d '\r')" == "FAIL flat "* ]] || fail "drop-edit fault not caught (rc=$rc)"
echo "bench: fingerprint $win_fp, 4 traces PASS for: $impls; planted fault caught"

# W5: a real run row with Windows memory columns.
row=$(wine_run "$W/markdow-bench.exe" run --impl flat --doc "$fx/doc-64k-s1.md" --trace "$fx/64k-s1-typing.trace" \
  --rep 1 --experiment wine-smoke --commit 0000000 2>&1 | tr -d '\r') || fail "run: $row"
why=$(printf '%s\n%s\n' "$(build/markdow-bench header)" "$row" | awk -F'\t' 'NR == 1 { for (i = 1; i <= NF; i++) c[$i] = i; n = NF; next }
  NF != n { print "row has " NF " fields"; exit }
  $c["peak_rss_kib"] != "na" { print "peak_rss_kib is not na"; exit }
  $c["peak_working_set_kib"] !~ /^[1-9][0-9]*$/ || $c["private_usage_kib"] !~ /^[1-9][0-9]*$/ { print "Windows memory columns missing"; exit }
  { print "" }')
[[ -z "$why" ]] || fail "run row: $why"
echo "run: os=$(awk -F'\t' '{print $11}' <<<"$row"); 27 columns with Windows memory"
echo "PASS: Windows smoke under Wine"
