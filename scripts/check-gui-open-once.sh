#!/usr/bin/env bash
# MKD-79a: a file that is open somewhere is not opened again. The second process is started as Explorer does it.
set -euo pipefail
name="open once"
source scripts/gui-windows.sh
fresh() { head -c 3000000 /dev/zero | tr '\0' a > "$work/文档/big.md"; printf '甲' > "$work/文档/甲 a.md"; printf '乙' > "$work/文档/b.md"; ln -f "$work/文档/甲 a.md" "$work/文档/hard.md"; rm -f "$work"/done*; }

first "open $dir/文档/甲 a.md" "type x" "key shift+left" "show-window min" "pause 1" "await-file $dir/done1" "expect-foreground" \
  "expect-windows 1" "expect-text x甲" "expect-caret 0" "expect-selection x" "expect-dirty 1" "cmd save" "pause 1" "await-file $dir/done" "expect-windows 1" "expect-text x甲"
returns "$win\\文档\\甲 A.MD"
touch "$work/done1"
for _ in $(seq 40); do [[ $(grep -c '^ok   pause 1$' "$work/a.log") == 2 ]] && break; sleep 0.25; done
returns "$win\\文档\\..\\文档\\甲 a.md"        # saved: a new file on disk
(cd "$work/文档" && returns "甲 a.md")
printf '丙' > "$work/文档/new" && mv "$work/文档/new" "$work/文档/甲 a.md"  # replaced from outside
returns "$dir/文档/甲 a.md"
ln "$work/文档/甲 a.md" "$work/文档/another.md"
returns "$win\\文档\\another.md"
first_passes "the window that has the file comes to the front, whatever the path looks like"

first "open $dir/文档/甲 a.md" "pause 1" "await-file $dir/done" "expect-windows 1" "expect-text 甲"
returns "$win\\文档\\hard.md"
rm "$work/文档/hard.md" && mv "$work/文档/甲 a.md" "$work/文档/改名.md"
returns "$win\\文档\\改名.md"
first_passes "a hard link and a renamed file are the same file"

first "new" "pause 1" "await-text 乙" "expect-title b.md - markdow" "expect-windows 1" "await-file $dir/done"
returns "$win\\文档\\b.md"
first_passes "a blank window takes the file"

first "open $dir/文档/甲 a.md" "pause 1" "expect-windows 2" "pause 1000" "await-file $dir/done1" "expect-foreground" "expect-windows 2" "await-file $dir/done"
"$WINE" "$EXE" >/dev/null 2>&1 & APPS+=($!)
for _ in $(seq 60); do grep -q '^ok   pause 1000$' "$work/a.log" && break; sleep 0.25; done
returns "$win\\文档\\甲 a.md"
touch "$work/done1"
first_passes "the window that has the file is asked before a blank one"
close_others

first "new" "type x" "cmd undo" "expect-text " "pause 1" "expect-windows 2" "expect-text " "cmd redo" "expect-text x" "await-file $dir/done"
stays "$win\\文档\\b.md"
first_passes "a window with something to redo is not blank"
close_others

# Windows without text that are busy, and one that promised to open a file and is typed into before it does.
first "new" "enable 0" "request take 0 $esc\\\\b.md" "enable 1" "open-find" "request take 0 $esc\\\\b.md" "close-find" \
  "begin-open $dir/文档/big.md" "request take 0 $esc\\\\b.md" "request have 1 $esc\\\\BIG.md" "await-open 1" "request have 1 $esc\\\\big.md" \
  "new" "request type 1 $esc\\\\b.md" "pause 1" "expect-windows 2" "expect-text x" "await-file $dir/done"
first_passes "busy windows are not blank, and a promised file is opened elsewhere"
close_others

# A window that asks its user something must not keep the second start waiting: that one would open the file, too.
# The first window here is one as users have it; the self-test never shows a message box.
for change in replaced deleted; do
  first "new" "type x" "pause 1" "await-file $dir/done1" "expect-windows 2" "show-window min" "show-window normal" "pause 500" "expect-foreground" "await-file $dir/done2" "expect-windows 2" "expect-text x" "await-file $dir/done"
  stays "$win\\文档\\甲 a.md"
  touch "$work/done1"
  for _ in $(seq 60); do grep -q '^ok   expect-foreground' "$work/a.log" && break; sleep 0.25; done
  if [[ $change == replaced ]]; then printf '丙' > "$work/文档/new" && mv "$work/文档/new" "$work/文档/甲 a.md"; else rm "$work/文档/甲 a.md"; fi
  returns "$win\\文档\\甲 a.md"
  touch "$work/done2"
  first_passes "a window that asks about its $change file still answers"
  close_others
done

# Both ask at the same moment; without the lock both open a window, or both get the blank one.
for round in 1 2 3; do
  first "open $dir/文档/b.md" "pause 1" "hold-lock 3000" "expect-windows 2" "pause 3000" "expect-windows 2" "await-file $dir/done"
  stays "$win\\文档\\甲 a.md"
  stays "$win\\文档\\甲 a.md"
  first_passes "one file started twice at once, round $round"
  close_others
done
first "new" "pause 1" "hold-lock 3000" "expect-windows 2" "pause 3000" "expect-windows 2" "await-file $dir/done"
stays "$win\\文档\\甲 a.md"
stays "$win\\文档\\b.md"
first_passes "two files started at once with one blank window"
close_others

first "open $dir/文档/甲 a.md" "type x" "pause 1" "hang 7000" "expect-windows 2" "expect-text x甲" "expect-dirty 1" "cmd save" "expect-dirty 0" "expect-file $dir/文档/甲 a.md|x甲" "await-file $dir/done"
stays "$win\\文档\\甲 a.md"
first_passes "a window that does not answer does not keep the file closed, and can save it although both have it"
close_others

first "new" "request take 0 relative.md" \
  "bad-request late $esc\\\\b.md" "bad-request relative $esc\\\\b.md" "bad-request embedded $esc\\\\b.md" \
  "bad-request unterminated $esc\\\\b.md" "bad-request odd $esc\\\\b.md" "bad-request short $esc\\\\b.md" \
  "bad-request none $esc\\\\b.md" "bad-request magic $esc\\\\b.md" "bad-request quote $esc\\\\b\".md" \
  "request have 0 $esc\\\\b.md" "request take 1 $esc\\\\b.md" "request take 0 $esc\\\\甲 a.md" "request only 1 $esc\\\\b.md" "request only 0 $esc\\\\甲 a.md" \
  "request have 1 $esc\\\\b.md" "await-text 乙" "request have 1 $esc\\\\b.md" "request take 0 $esc\\\\甲 a.md" \
  "request have 0 $esc\\\\甲 a.md" "bad-request kind $esc\\\\b.md" "pause 1" "await-file $dir/done"
first_passes "malformed requests are ignored"
echo 'PASS: a file is opened once: front window, other paths, blank window, two starts at once, no answer, malformed requests'
