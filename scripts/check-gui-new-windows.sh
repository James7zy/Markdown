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
  printf '[乙](b.md) [丙](c%%20c.md#丙) [己](links.md#尾) [辛](hard.md)\n\n# 尾' > "$work/文档/links.md"
  printf '# 头\n\n# 丙\n' > "$work/文档/c c.md"
  printf '[乙](b.md)' > "$work/文档/one.md"
  seq 400 > "$work/文档/long.md"
  head -c 3000000 /dev/zero | tr '\0' a > "$work/文档/big.md"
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

first "open $dir/文档/a.md" "type x" "no-message" "pause 1" "cmd new" "expect-windows 2" "await-title 未命名 - markdow" "expect-no-message" \
  "open-dialog $dir/文档/b.md" "await-title b.md - markdow" "expect-windows 2" "expect-no-message" \
  "open-dialog $dir/文档/a.md" "open-dialog $dir/文档/B.md" "pause 1500" "expect-windows 2" "expect-no-message" \
  "drop - $dir/图.png|$dir/文档/c c.md" "await-title c c.md - markdow" "expect-windows 3" \
  "expect-text x甲" "expect-caret 1" "expect-dirty 1" "expect-title *a.md - markdow" "expect-no-message" "cmd undo" "expect-text 甲" "await-file $dir/done"
first_passes "a window with a document keeps it: new, open and drop go elsewhere"
close_others

# The place on screen stays too, and a changed file is not passed over when it is opened again in the front window.
first "open $dir/文档/long.md" "scroll-to 300" "expect-top-line 300" "cmd new" "expect-top-line 300" "expect-windows 2" "show-window min" "show-window normal" "pause 1" "await-file $dir/done1" \
  "no-message" "open-dialog $dir/文档/long.md" "pause 1500" "expect-message 已经变化" "expect-windows 2" "await-file $dir/done"
printf '新' > "$work/文档/new" && mv "$work/文档/new" "$work/文档/long.md"
touch "$work/done1"
first_passes "the view stays, and opening the same file again tells about a change"
close_others

# A draft of an earlier crash: a start by the user asks about it, a window opened from another one must not, because
# its user is already typing.
drafts=$(echo "$WINEPREFIX"/drive_c/users/*/AppData/Local | head -1)/markdow/recovery
mkdir -p "$drafts"
draft="$drafts/0123456789abcdef0123456789abcdef.mkdr"
printf 'no draft' > "$draft"
first "type x" "cmd new" "expect-windows 2" "open-dialog $dir/文档/b.md" "open-dialog $dir/文档/a.md" "expect-windows 3" "expect-dialogs 0" "pause 1" \
  "expect-windows 4" "expect-dialogs 1" "await-file $dir/done"
"$WINE" "$EXE" >/dev/null 2>&1 & APPS+=($!)
first_passes "only a start by the user asks about a draft"
close_others
[[ -f "$draft" ]] || fail "the draft is gone"
rm -f "$draft" "${draft%.mkdr}.lock"

# While a file is being read nothing else is opened; a failed file is not ours; other blank windows are not used.
first "new" "begin-open $dir/文档/big.md" "drop - $dir/文档/b.md" "await-open 1" "pause 500" "expect-windows 1" "new" \
  "open-dialog $dir/文档/none.md" "expect-message 无法打开" "request have 0 $esc\\\\none.md" "pause 1" "expect-windows 2" \
  "open-dialog $dir/文档/a.md" "expect-text 甲" "expect-windows 2" "await-title 未命名 - markdow" "await-file $dir/done"
"$WINE" "$EXE" >/dev/null 2>&1 & APPS+=($!)
first_passes "a busy window, a missing file, and two blank windows"
close_others

first "type x" "pause 1" "await-title b.md - markdow" "answer no" "new" "expect-windows 2" "cmd new" "pause 1500" "expect-windows 2" "show-window min" "show-window normal" \
  "open-dialog $dir/文档/b.md" "pause 500" "expect-windows 2" "expect-text " "expect-title 未命名 - markdow" \
  "open-dialog $dir/文档/a.md" "expect-text 甲" "expect-title a.md - markdow" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "a blank window opens a file itself, but not one that another window has"
close_others

first "open $dir/文档/links.md" "type x" "reading" "no-message" "pause 1" "await-title b.md - markdow" "ctrl-click 乙" "pause 500" \
  "expect-no-message" "expect-title *links.md - 阅读模式 - markdow" "expect-mode reading" "expect-windows 2" "request have 0 $esc\\\\b.md" "ctrl-click 己" "expect-no-message" "expect-title *links.md - 阅读模式 - markdow" \
  "answer cancel" "ask-meanwhile $esc\\\\c c.md" "ctrl-click 丙" "expect-asked no" "expect-message 是否保存" "expect-title *links.md - 阅读模式 - markdow" "request have 0 $esc\\\\c c.md" \
  "answer no" "ctrl-click 丙" "expect-title c c.md - 阅读模式 - markdow" "expect-mode reading" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "a link to a file that another window has leads there, others open here"
close_others

# A hard link is refused, also when another window has its file: nobody is asked before that check.
first "open $dir/文档/links.md" "reading" "pause 1" "await-title a.md - markdow" "show-window min" "show-window normal" "ctrl-click 辛" \
  "expect-message 无法打开链接" "pause 300" "expect-foreground" "await-file $dir/done"
ln "$work/文档/a.md" "$work/文档/hard.md"
stays "$win\\文档\\a.md"
first_passes "a refused link leads nowhere"
rm "$work/文档/hard.md"
close_others

# Enter follows the link and nothing more: its character must not reach the document that comes (0.1.7 put a line there).
for held in "" " held" " twice"; do
  first "open $dir/文档/one.md" "reading" "enter$held" "pause 500" "expect-title b.md - 阅读模式 - markdow" "expect-dirty 0" "expect-text 乙" \
    "reading" "enter" "expect-dirty 1" "pause 1" "await-file $dir/done"
  first_passes "Enter on a link changes no document$held"
done

# The first window waits for the lock while its holder asks it: it must answer, and open the file once it has the lock.
for ask in "1 $esc\\\\b.md" "0 $esc\\\\c c.md"; do  # its own file, and one that it must not take as well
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
