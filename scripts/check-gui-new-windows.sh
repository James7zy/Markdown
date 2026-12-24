#!/usr/bin/env bash
# MKD-79b: new, open, drop and links leave the document of this window alone. The other windows are real processes.
set -euo pipefail
EXE=$(realpath "$EXE")  # one start is from another directory
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-new.XXXXXX")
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
fail() { echo "FAIL: new windows: $1" >&2; [[ -f "$work/a.log" ]] && grep -v '^ok' "$work/a.log" >&2; exit 1; }
mkdir "$work/文档"
fresh() {
  printf '甲' > "$work/文档/a.md"
  printf '乙' > "$work/文档/b.md"
  printf '[乙](b.md) [丙](c.md#丙)' > "$work/文档/links.md"
  printf '# 头\n\n# 丙\n' > "$work/文档/c.md"
  rm -f "$work"/done*
}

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

first "open $dir/文档/a.md" "type x" "no-message" "pause 1" "cmd new" "expect-windows 2" "await-title 未命名 - markdow" \
  "open-dialog $dir/文档/b.md" "await-title b.md - markdow" "expect-windows 2" \
  "open-dialog $dir/文档/a.md" "open-dialog $dir/文档/B.md" "pause 1500" "expect-windows 2" \
  "drop - $dir/文档/c.md" "await-title c.md - markdow" "expect-windows 3" \
  "expect-text x甲" "expect-caret 1" "expect-dirty 1" "expect-title *a.md - markdow" "expect-no-message" "cmd undo" "expect-text 甲" "await-file $dir/done"
first_passes "a window with a document keeps it: new, open and drop go elsewhere"
close_others

first "type x" "pause 1" "await-title b.md - markdow" "answer no" "new" "expect-windows 2" "cmd new" "pause 1500" "expect-windows 2" "show-window min" "show-window normal" \
  "open-dialog $dir/文档/b.md" "pause 500" "expect-windows 2" "expect-text " "expect-title 未命名 - markdow" \
  "open-dialog $dir/文档/a.md" "expect-text 甲" "expect-title a.md - markdow" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "a blank window opens a file itself, but not one that another window has"
close_others

first "open $dir/文档/links.md" "type x" "reading" "no-message" "pause 1" "await-title b.md - markdow" "ctrl-click 乙" "pause 500" \
  "expect-no-message" "expect-title *links.md - 阅读模式 - markdow" "expect-mode reading" "expect-windows 2" \
  "answer cancel" "ctrl-click 丙" "expect-message 是否保存" "expect-title *links.md - 阅读模式 - markdow" "request have 0 $esc\\\\c.md" \
  "answer no" "ctrl-click 丙" "expect-title c.md - 阅读模式 - markdow" "expect-mode reading" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "a link to a file that another window has leads there, others open here"
close_others

# The first window waits for the lock while its holder asks it: it must answer, and open the file once it has the lock.
for ask in "1 $esc\\\\b.md" "0 $esc\\\\c.md"; do  # its own file, and one that it must not take as well
  first "new" "pause 1" "await-file $dir/done1" "open-dialog $dir/文档/b.md" "expect-text 乙" "expect-windows 2" "await-file $dir/done"
  printf '%s\n' "open $dir/文档/a.md" "lock-and-ask $ask" "await-file $dir/done2" > "$work/b.txt"
  : > "$work/b.log"
  "$WINE" "$EXE" --self-test "$dir/b.txt" "$dir/b.log" >/dev/null 2>&1 &
  APPS+=($!)
  for _ in $(seq 60); do grep -q '^locked' "$work/b.log" && break; sleep 0.1; done
  touch "$work/done1"
  first_passes "a window that waits for its turn still answers: $ask"
  touch "$work/done2"
  wait "${APPS[-1]}" || true
  grep -q '^PASS: ' "$work/b.log" || { cat "$work/b.log" >&2; fail "the one ahead did not get its answer in time"; }
  close_others
done
echo 'PASS: new, open, drop and links leave the document alone; blank and other windows are used; no deadlock'
