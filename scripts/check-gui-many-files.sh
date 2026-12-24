#!/usr/bin/env bash
# MKD-79c: several documents at once get a window each, and Save As spares a file that another window has.
set -euo pipefail
name="many files"
source scripts/gui-windows.sh
fresh() {
  printf '甲' > "$work/文档/a.md"
  printf '乙' > "$work/文档/b.md"
  printf '丙' > "$work/文档/c c.md"
  printf 'x' > "$work/文档/图.png"
  for i in $(seq 21); do printf '%s' "$i" > "$work/文档/n$i.md"; done
  rm -f "$work"/done* "$work/文档/hard.md"
}
d="$dir/文档"
titles() { for t in "$@"; do printf '%s\n' "await-title $t.md - markdow"; done; }
numbered() { local s=""; for i in $(seq "$1"); do s+="|$d/n$i.md"; done; printf '%s' "${s#|}"; }

first "new" "pause 1" "drop - $d/a.md|$d/none.md|$d/图.png|$d/b.md" "expect-text 甲" "expect-title a.md - markdow" "expect-dirty 0" \
  "await-title b.md - markdow" "expect-windows 3" "expect-dialogs 1" "expect-windows 3" "await-file $dir/done"
first_passes "three documents and a picture on a blank window, one document missing"
close_others

first "type x" "pause 1" "await-title b.md - markdow" "no-message" "drop - $d/a.md|$d/b.md|$d/c c.md" "await-title a.md - markdow" "await-title c c.md - markdow" \
  "expect-windows 4" "pause 1000" "expect-windows 4" "expect-text x" "expect-dirty 1" "expect-no-message" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "three documents on a window with text, one of them open already"
close_others

first "type x" "pause 1" "await-title b.md - markdow" "answer no" "new" "drop - $d/b.md|$d/a.md" "await-text 甲" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "the first one open elsewhere: the blank window is still used for the next"
close_others

# What the user has to answer for one file keeps no other file waiting.
first "new" "slow-box 4000" "pause 1" "drop - $d/none.md|$d/a.md|$d/b.md" "expect-message 无法打开文件" "expect-meanwhile 3" "await-title a.md - markdow" \
  "await-title b.md - markdow" "await-file $dir/done"
first_passes "a message about the first one does not hold up the others"
close_others

# The program is gone, as after an uninstall: one message names every file that did not open, the first one opens here.
exe=$EXE
mkdir -p "$work/app"
cp "$exe" "$work/app/markdow.exe"
EXE=$work/app/markdow.exe
first "new" "pause 1" "await-file $dir/done1" "slow-box 500" "drop - $d/a.md|$d/b.md|$d/c c.md" "expect-text 甲" "expect-message b.md" "expect-message c c.md" \
  "no-message" "drop - $d/b.md|$d/c c.md" "expect-message b.md" "expect-message c c.md" "expect-text 甲" "expect-windows 1" "await-file $dir/done"
mv "$work/app/markdow.exe" "$work/app/gone.exe"
touch "$work/done1"
first_passes "files that no window could be started for are named"
EXE=$exe
close_others

mapfile -t all < <(titles $(seq -f 'n%.0f' 2 20))
first "new" "pause 1" "drop - $(numbered 21)" "expect-message 最多打开 20" "expect-text " "pause 1000" "expect-windows 1" "no-message" \
  "drop - $(numbered 20)" "expect-text 1" "${all[@]}" "expect-windows 20" "expect-no-message" "await-file $dir/done"
first_passes "twenty at once, but not twenty-one"
close_others

first "type x" "pause 1" "await-title a.md - markdow" "await-title b.md - markdow" "await-title c c.md - markdow" "expect-windows 4" "await-file $dir/done"
(cd "$work/文档" && exec "$WINE" "$EXE" a.md b.md "c c.md") >/dev/null 2>&1 & APPS+=($!)
first_passes "several files on the command line"
close_others
first "type x" "pause 1" "await-file $dir/done1" "expect-dialogs 1" "expect-windows 1" "await-file $dir/done"
(cd "$work/文档" && exec "$WINE" "$EXE" n{1..21}.md) >/dev/null 2>&1 & APPS+=($!)
sleep 3; touch "$work/done1"
first_passes "too many files on the command line"
close_others

first "type x" "pause 1" "await-title b.md - markdow" "show-window min" "show-window normal" "answer yes" \
  "expect-save-fails $d/b.md" "expect-message 正在另一个 markdow 窗口中打开" "expect-save-fails $d/B.MD" "expect-message 正在另一个" \
  "expect-save-fails $d/hard.md" "expect-message 正在另一个" "pause 300" "expect-foreground" \
  "expect-title *未命名 - markdow" "expect-dirty 1" "expect-file $d/b.md|乙" \
  "saveas $d/a.md" "expect-file $d/a.md|x" "type y" "saveas $d/A.md" "expect-file $d/a.md|xy" \
  "await-file $dir/done1" "expect-windows 1" "answer no" "expect-save-fails $d/b.md" "expect-message 是否替换" "answer yes" "saveas $d/b.md" \
  "expect-file $d/b.md|xy" "await-file $dir/done"
ln "$work/文档/b.md" "$work/文档/hard.md"
stays "$win\\文档\\b.md"
for _ in $(seq 80); do grep -q '^ok   expect-file .*a.md|xy' "$work/a.log" && break; sleep 0.25; done
kill "${APPS[-1]}"
touch "$work/done1"
first_passes "Save As spares a file that another window has, until that is closed"
close_others
echo 'PASS: several documents at once, limits, the command line, and Save As onto the file of another window'
