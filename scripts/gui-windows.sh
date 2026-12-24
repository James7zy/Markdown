# Sourced by the checks with several real windows (MKD-79). Before: EXE and name; after: fresh(), the sample files.
EXE=$(realpath "$EXE")  # one start is from another directory
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-win.XXXXXX")
APPS=()
kill_all() {  # Wine's taskkill ends one process of that name at a time; at most 60
  for _ in $(seq 60); do "$WINE" taskkill /f /im "$(basename "$EXE")" >/dev/null 2>&1 || break; done
}
cleanup() {
  kill_all
  for p in ${APPS[@]+"${APPS[@]}"}; do kill "$p" 2>/dev/null || true; done
  wait 2>/dev/null || true
  rm -rf "$work"
}
trap cleanup EXIT
dir="C:/$(basename "$work")"
win="C:\\$(basename "$work")"
esc="C:\\\\$(basename "$work")\\\\文档"  # in a step
fail() { echo "FAIL: $name: $1" >&2; [[ -f "$work/a.log" ]] && grep -v '^ok' "$work/a.log" >&2; exit 1; }
mkdir "$work/文档"
first() {  # <steps>: the window that is there before
  fresh
  printf '%s\n' "$@" > "$work/a.txt"
  : > "$work/a.log"
  timeout 90 "$WINE" "$EXE" --self-test "$dir/a.txt" "$dir/a.log" >/dev/null 2>&1 &
  FIRST=$!
  APPS+=("$FIRST")
  for _ in $(seq 80); do grep -q '^ok   pause 1$' "$work/a.log" && return; sleep 0.25; done
  fail "the first window did not get ready"
}
first_passes() {
  touch "$work/done"
  wait "$FIRST" || true
  grep -q '^PASS: ' "$work/a.log" || fail "$1"
  echo "ok   $1"
}
returns() {  # <file>: a second start that ends by itself, with success
  local rc=0
  timeout 15 "$WINE" "$EXE" "$1" >/dev/null 2>&1 || rc=$?
  [[ $rc == 0 ]] || fail "a second start with $1 ended with $rc"
}
stays() { "$WINE" "$EXE" "$1" >/dev/null 2>&1 & APPS+=($!); }
close_others() {  # also those that a window started; only in our own prefix
  kill_all
  wait 2>/dev/null || true
  APPS=()
}
