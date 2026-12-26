#!/usr/bin/env bash
# MKD-80a: a file opens where the user left it. Every step list is a process of its own.
set -euo pipefail
name="places"
source scripts/gui-windows.sh
d="$dir/文档"
run() {  # <name> <steps...>
  printf '%s\n' "places" "${@:2}" > "$work/a.txt"
  : > "$work/a.log"
  timeout 60 "$WINE" "$EXE" --self-test "$dir/a.txt" "$dir/a.log" >/dev/null 2>&1 || true
  grep -q '^PASS: ' "$work/a.log" || fail "$1"
  echo "ok   $1"
}
mkdir "$work/文档/另一处"
lines() { for i in $(seq "$1"); do printf '第 %s 行 😀 text\r\n' "$i"; done; }
{ printf '\xEF\xBB\xBF'; lines 300; } > "$work/文档/a.md"
lines 200 > "$work/文档/另一处/a.md"
{ printf 'w %.0s' {1..4500}; echo; lines 5; } > "$work/文档/wide.md"
lines 60000 > "$work/文档/big.md"  # over 1 MiB: opened in the background
cp "$work/文档/a.md" "$work/before.md"

run "nothing is stored before the first file" "cmd forget-places" "type x" "answer no" "expect-close 1"
run "leaving a file" "expect-places 0" "open $d/a.md" "expect-caret 3" "expect-top-line 0" "goto 40" "key right" "key right" "key right" "scroll-to 150" "expect-close 1"
# The caret is not on the first screen of either: opening must not scroll to it.
run "back to caret and scroll place" "expect-places 1" "open $d/A.MD" "expect-top-line 150" "expect-line-column 40 3" "expect-selection " "expect-dirty 0" \
  "goto 200" "scroll-to 20" "open $d/另一处/a.md" "expect-top-line 0" "expect-caret 0" "goto 7" "scroll-to 3" "expect-close 1"
run "same name in two directories" "expect-places 2" "open $d/a.md" "expect-top-line 20" "expect-line-column 200 0" \
  "open $d/另一处/a.md" "expect-top-line 3" "expect-line-column 7 0"
cmp "$work/before.md" "$work/文档/a.md" || fail "the file changed"

run "rows of a wrapped line" "wrap-anyway 1" "open $d/wide.md" "expect-top-row 0" "scroll-rows 12" "expect-top-row 12" "expect-close 1"
run "rows again" "wrap-anyway 1" "open $d/wide.md" "expect-top-line 0" "expect-top-row 12" "expect-caret 0"

run "large file" "open $d/big.md" "goto 50000" "scroll-to 41000" "expect-close 1"
run "large file again" "open $d/big.md" "expect-top-line 41000" "expect-line-column 50000 0"
run "the user moved the preview" "begin-open $d/big.md" "expect-preview 第" "scroll-to 5" "await-open 1" "expect-top-line 5" "expect-caret 0"

run "the caret moved in the preview" "begin-open $d/big.md" "expect-preview 第" "key down" "await-open 1" "expect-top-line 0" "expect-line-column 2 0"
run "a new name: the old file keeps its place too" "open $d/另一处/a.md" "goto 9" "scroll-to 4" "saveas $d/copy.md" "goto 20" "scroll-to 15" "expect-close 1"
run "both of them" "open $d/另一处/a.md" "expect-top-line 4" "expect-line-column 9 0" "scroll-to 195" "open $d/copy.md" "expect-top-line 15" "expect-line-column 20 0"
run "the end of the same text stays where it was" "open $d/另一处/a.md" "expect-top-line 195"
lines 30 > "$work/文档/a.md"
run "a shorter file" "open $d/a.md" "expect-page-filled" "expect-line-column 31 0" "expect-dirty 0" "goto 25" "key right" "scroll-to 10" "expect-close 1"
lines 29 > "$work/文档/a.md"
run "a shorter file, minimized" "show-window min" "open $d/a.md" "show-window normal" "expect-page-filled" "expect-line-column 25 0" "scroll-to 28" "expect-close 1"
echo >> "$work/文档/a.md"
run "closed while still minimized" "show-window min" "open $d/a.md" "expect-close 1"
run "opened as usual then" "open $d/a.md" "expect-page-filled" "goto 29" "scroll-to 28" "expect-close 1"
for act in "type xy" "key up" "key delete"; do
  echo >> "$work/文档/a.md"
  run "after $act the view stays" "move-window 50 50 900 300" "open $d/a.md" "remember-top" "$act" "move-window 50 50 900 600" "expect-top-remembered" "answer no" "goto 29" "scroll-to 28" "expect-close 1"
done
echo >> "$work/文档/a.md"
run "a small window that grows" "move-window 50 50 400 150" "open $d/a.md" "move-window 50 50 900 600" "expect-page-filled" \
  "scroll-to 28" "move-window 50 50 900 700" "expect-top-line 28" "goto 25" "scroll-to 10" "expect-close 1"
{ lines 130; echo end; } > "$work/文档/a.md"
run "a longer file" "open $d/a.md" "expect-top-line 10" "expect-line-column 25 0" "expect-close 1"
: > "$work/文档/a.md"
run "an empty file" "open $d/a.md" "expect-caret 0" "expect-top-line 0" "expect-dirty 0"

lines 300 > "$work/文档/a.md"
run "changes thrown away" "open $d/a.md" "goto 100" "key right" "type xyz" "scroll-to 90" "answer no" "expect-close 1"
run "only the line then" "open $d/a.md" "expect-top-line 90" "expect-line-column 100 0" "key right" "type xyz" "scroll-to 80" "cmd save" "scroll-to 80" "expect-close 1"
run "changes saved" "open $d/a.md" "expect-top-line 80" "expect-line-column 100 4" "goto 5" "scroll-to 2" "type q" "answer cancel" "expect-close 0"
run "a cancelled close stores nothing" "open $d/a.md" "expect-top-line 80" "expect-line-column 100 4" "reading" "goto 110" "scroll-to 1" "expect-close 1"
run "closed in reading mode: the source place" "open $d/a.md" "await-reading" "expect-mode reading" "expect-top-line 0" "reading" "expect-top-line 80" "expect-line-column 110 0" "expect-close 1"

run "logging off, but somebody refused" "open $d/a.md" "goto 120" "scroll-to 70" "expect-endsession 1" "end-session 0"
run "logging off" "open $d/a.md" "expect-top-line 80" "expect-line-column 110 0" "goto 130" "scroll-to 60" "expect-endsession 1" "end-session 1"
run "loading again after a change outside" "open $d/a.md" "expect-top-line 60" "expect-line-column 130 0" "answer yes" "external-replace $(printf 'x\\n%.0s' {1..100})" "activate" \
  "expect-message 是否重新加载" "expect-top-line 60" "expect-line-column 101 0" "expect-dirty 0"
lines 300 > "$work/文档/a.md"

printf '[a](a.md)\n' > "$work/文档/link.md"
run "a link starts at the top, and the page left is remembered" "open $d/link.md" "key right" "reading" "enter" "await-reading" "expect-title a.md - 阅读模式 - markdow" "reading" \
  "expect-top-line 0" "expect-caret 0" "open $d/link.md" "expect-caret 1" "await-reading" "expect-mode reading" "reading" "expect-caret 1"

# MKD-80b: back to reading mode. Its text has other lines than the source.
{ printf '# 标题\n\n[b](a.md)\n\n'; for i in $(seq 200); do printf '第 %s 段 😀\n\n' "$i"; done; } > "$work/文档/r.md"
cp "$work/文档/r.md" "$work/r.md"
run "leaving in reading mode" "open $d/r.md" "expect-mode source" "goto 90" "scroll-to 70" "reading" "scroll-to 150" "reading-caret 37" "expect-close 1"
run "back to reading, and to the source under it" "open $d/r.md" "await-reading" "expect-mode reading" "expect-top-line 150" "expect-reading-caret 37" "expect-dirty 0" \
  "expect-no-message" "reading" "expect-mode source" "expect-top-line 70" "expect-line-column 90 0" "reading" "scroll-to 120" "open $d/link.md" "open $d/r.md" "await-reading" "expect-mode reading" "expect-top-line 120" "expect-close 1"
cmp "$work/r.md" "$work/文档/r.md" || fail "the file changed"
for act in "type x" "key delete" "key down" "scroll-to 3" "key escape" "open-find" "compose" "menu-opens" "cmd selectall" "outline"; do
  run "at once $act: the source stays" "begin-return $d/r.md" "$act" "await-reading" "expect-mode source" "answer no"
done
run "what an input method commits later is kept" "begin-return $d/r.md" "compose" "await-reading" "ime 中文" "expect-mode source" "expect-dirty 1" "expect-line-column 90 2" "answer no"
run "searched, and closed the dialog at once" "begin-return $d/r.md" "open-find" "close-find" "await-reading" "expect-mode source"
run "given up, then closed" "begin-return $d/r.md" "key escape" "expect-close 1"
run "is source mode" "open $d/r.md" "await-reading" "expect-mode source" "reading" "scroll-to 120" "expect-close 1"
run "typed text is kept" "begin-return $d/r.md" "type x" "await-reading" "expect-mode source" "expect-dirty 1" "expect-line-column 90 1"
run "closed before the view is there" "begin-return $d/r.md" "expect-close 1"
run "still reading" "open $d/r.md" "await-reading" "expect-mode reading" "expect-top-line 120" "expect-close 1"
run "a changed file, loaded again while reading" "open $d/r.md" "await-reading" "expect-mode reading" "answer yes" "external-replace $(printf 'x\\n\\n%.0s' {1..60})" "activate" "expect-message 是否重新加载" \
  "await-reading" "expect-mode reading" "expect-page-filled" "expect-dirty 0" "expect-close 1"
run "again, now with room for more" "open $d/r.md" "await-reading" "expect-mode reading" "scroll-to 110" "expect-close 1"
printf 'x\n\n%.0s' {1..50} > "$work/文档/r.md"
run "minimized, changed, and in reading mode" "show-window min" "open $d/r.md" "await-reading" "show-window normal" "expect-mode reading" "expect-page-filled" "expect-close 1"
printf 'x\n\n%.0s' {1..40} > "$work/文档/r.md"
printf 'x\n\n%.0s' {1..150} > "$work/文档/r.md"
run "far down in both" "open $d/r.md" "await-reading" "expect-mode reading" "reading" "goto 290" "scroll-to 280" "reading" "scroll-to 280" "expect-close 1"
printf 'x\n\n%.0s' {1..45} > "$work/文档/r.md"
run "minimized with both" "show-window min" "open $d/r.md" "await-reading" "show-window normal" "expect-mode reading" "expect-page-filled" "expect-close 1"
run "and the source when shown" "open $d/r.md" "await-reading" "expect-mode reading" "expect-page-filled" "reading" "expect-page-filled" "reading" "expect-close 1"
printf 'x\n\n%.0s' {1..150} > "$work/文档/r.md"
run "far down in both again" "open $d/r.md" "await-reading" "reading" "goto 290" "scroll-to 280" "reading" "scroll-to 280" "expect-close 1"
printf 'x\n\n%.0s' {1..45} > "$work/文档/r.md"
run "minimized, then back to the source in the same window" "show-window min" "open $d/r.md" "await-reading" "show-window normal" "expect-mode reading" "reading" "expect-mode source" "expect-page-filled" "reading" "expect-close 1"
printf 'x\n\n%.0s' {1..40} > "$work/文档/r.md"
run "restored before the reading view is there" "show-window min" "begin-return $d/r.md" "show-window normal" "await-reading" "expect-mode reading" "expect-page-filled" "expect-close 1"
{ printf '# 标题\n\n'; head -c 9000000 /dev/zero | tr '\0' 'w'; } > "$work/文档/r.md"
run "too large to read now" "open $d/r.md" "await-reading" "expect-mode source" "expect-message 上限" "expect-dirty 0"
{ for i in $(seq 60000); do printf '第 %s 段 😀 text\n\n' "$i"; done; } > "$work/文档/big.md"
run "a large file" "open $d/big.md" "await-reading" "goto 100" "reading" "scroll-to 50000" "expect-close 1"
run "a large file in reading mode" "open $d/big.md" "await-reading" "expect-mode reading" "expect-top-line 50000" "reading" "expect-line-column 100 0" "expect-close 1"
run "source mode is remembered too" "open $d/big.md" "await-reading" "expect-mode source"

run "damaged records" "damage-places" "open $d/a.md" "expect-top-line 0" "expect-caret 0" "open $d/link.md" "expect-caret 0"
run "two hundred files" "cmd forget-places" "expect-places 0" "fill-places 200" "expect-places 200" "expect-place-used 1 1" "open $d/a.md" "goto 9" "expect-close 1"
run "the oldest one is forgotten" "expect-places 200" "expect-place-used 1 0" "expect-place-used 2 1" "expect-place-used 200 1" "open $d/a.md" "expect-line-column 9 0" \
  "expect-close 1"
run "damaged ones go first" "damage-place 3" "expect-place-used 3 0" "open $d/copy.md" "expect-close 1"
run "not the oldest" "expect-places 200" "expect-place-used 2 1" "expect-place-used 4 1"
run "used again" "expect-places 200" "expect-place-used 2 1"

stored=$("$WINE" reg query 'HKCU\Software\markdow-self-test\Places' 2>/dev/null | tr -d '\r')
[[ $(grep -cE '^ +[0-9a-f]{16} +REG_BINARY +[0-9A-F]+$' <<< "$stored") == 200 ]] || fail "the names or types in the registry"
grep -qiE '\.md|文档|2E006D006400|2E6D64' <<< "$stored" && fail "a path is in the registry"
run "forgotten on request, other settings stay" "setting FontSize 17" "keep-settings" "open $d/a.md" "goto 30" "cmd forget-places" "expect-message 已清除" "expect-places 0" \
  "expect-setting FontSize 17" "expect-close 1"
run "and remembered from then on" "expect-places 1" "open $d/a.md" "expect-line-column 30 0" "cmd defaults" "expect-places 1" "cmd forget-places"

# As users start it: its own key.
key='HKCU\Software\markdow\Places'
"$WINE" reg delete "$key" /f >/dev/null 2>&1 || true
stays "$win\\文档\\link.md"
run "an ordinary window" "await-title link.md - markdow" "close-window link.md - markdow" "expect-windows 1" "expect-places 0"
[[ $("$WINE" reg query "$key" 2>/dev/null | grep -c REG_BINARY) == 1 ]] || fail "an ordinary window stored nothing"
# Its start also looks for drafts, which the self-test does not.
own='HKCU\Software\markdow-self-test\Places'
for file in r.md big.md; do
  { for i in $(seq $([[ $file == r.md ]] && echo 200 || echo 60000)); do printf '第 %s 段 😀 text\n\n' "$i"; done; } > "$work/文档/$file"
  run "$file left in reading mode" "cmd forget-places" "open $d/$file" "reading" "scroll-to 150" "expect-close 1"
  "$WINE" reg delete "$key" /f >/dev/null 2>&1 || true
  "$WINE" reg copy "$own" "$key" /f >/dev/null 2>&1
  stays "$win\\文档\\$file"
  run "$file started as users do" "await-title $file - 阅读模式 - markdow" "close-window $file - 阅读模式 - markdow" "expect-windows 1"
  "$WINE" reg copy "$key" "$own" /f >/dev/null 2>&1
  run "$file is still where it was" "open $d/$file" "await-reading" "expect-mode reading" "expect-top-line 150"
done
"$WINE" reg delete "$key" /f >/dev/null 2>&1 || true
"$WINE" reg delete 'HKCU\Software\markdow-self-test' /f >/dev/null 2>&1 || true
echo 'PASS: places over a restart: caret, scroll, rows, reading mode, large, changed and same-named files, links, limits, forgetting'
