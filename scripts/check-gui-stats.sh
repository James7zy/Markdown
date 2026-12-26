#!/usr/bin/env bash
# MKD-77: the statistics panel, next to a document that is edited, saved and replaced meanwhile.
set -euo pipefail
name="statistics"
source scripts/gui-windows.sh
d="$dir/文档"
run() {  # <name> <steps...>
  printf '%s\n' "${@:2}" > "$work/a.txt"
  : > "$work/a.log"
  timeout 90 "$WINE" "$EXE" --self-test "$dir/a.txt" "$dir/a.log" >/dev/null 2>&1 || true
  grep -q '^PASS: ' "$work/a.log" || fail "$1"
  echo "ok   $1"
}
printf '\xEF\xBB\xBF# 标题 one two\r\n正文 it’s 😀\r\n' > "$work/文档/bom.md"
printf 'a\r\nb\nc 中\n' > "$work/文档/mixed.md"
{ for i in $(seq 400000); do printf '第 %s 行 some words 😀\n' "$i"; done; } > "$work/文档/big.md"
cp "$work/文档/bom.md" "$work/before.md"

run "each number, by hand" "open $d/bom.md" "cmd stats" "await-stats" "expect-stats-panel 4|3|21|3|41|UTF-8（有 BOM）|CRLF" "expect-stats-fit" "expect-dirty 0" \
  "open $d/mixed.md" "expect-stats-note 已变化" "expect-stats-panel —" "stats-button recount" "await-stats" "expect-stats-panel 1|3|5|4|11|UTF-8|混合：CRLF 1，LF 2" "expect-stats-fit" "expect-stats-fit 混合：CRLF 123,456,789，LF 123,456,789"
cmp "$work/before.md" "$work/文档/bom.md" || fail "the file changed"
run "an empty document, unsaved text, undo" "cmd stats" "await-stats" "expect-stats-panel 0|0|0|1|0|UTF-8|LF" "type 你好 word" "expect-stats-panel —" "expect-stats-note 已变化" \
  "stats-button recount" "await-stats" "expect-stats-panel 2|1|7|1|11|UTF-8|LF" "cmd undo" "expect-stats-panel —" "expect-text 你好 wor"
run "saving keeps the numbers" "type ab" "cmd stats" "await-stats" "saveas $d/new.md" "expect-stats-panel 0|1|2|1|2|UTF-8|LF" "expect-stats-note 统计完成"
run "reading mode: still the source" "open $d/bom.md" "reading" "cmd stats" "await-stats" "expect-stats-panel 4|3|21|3|41|UTF-8（有 BOM）|CRLF" "expect-mode reading"
run "one panel only" "type a" "cmd stats" "await-stats" "expect-panels 1" "cmd stats" "await-stats" "expect-panels 1" "expect-stats-panel 0|1|1|1|1|UTF-8|LF" \
  "stats-button close" "expect-panels 0" "cmd stats" "await-stats" "expect-panels 1" "expect-stats-panel 0|1|1|1|1|UTF-8|LF"

size=$(stat -c %s "$work/文档/big.md"); digits=$(for i in $(seq 400000); do printf '%s' "$i"; done | wc -c)
group() { sed ':a;s/\B[0-9]\{3\}\>/,&/;ta' <<< "$1"; }
large="$(group 800000)|$(group 800000)|$(group $((400000 * 17 + digits)))|$(group 400001)|$(group "$size")|UTF-8|LF"
run "a large file" "open $d/big.md" "cmd stats" "await-stats" "expect-stats-panel $large"
run "typing meanwhile" "open $d/big.md" "begin-stats" "expect-stats-note 正在统计" "expect-stats-panel —" "type x" "expect-stats-note 已变化" "pause 1500" "expect-stats-panel —" "expect-idle" "expect-dirty 1" "answer no"
run "saving meanwhile" "open $d/big.md" "begin-stats" "saveas $d/copy.md" "await-stats" "expect-stats-panel $large"
run "searching meanwhile" "open $d/big.md" "begin-stats" "find 第 399999 行" "expect-selection 第 399999 行" "await-stats" "expect-stats-panel $large"
run "closing the panel meanwhile" "open $d/big.md" "begin-stats" "stats-button close" "expect-panels 0" "pause 500" "expect-idle" "cmd stats" "await-stats" "expect-stats-panel $large"
run "closing the window meanwhile" "open $d/big.md" "begin-stats" "expect-close 1"
# While another document is opened, the window already shows its beginning: no number may be there.
run "opening meanwhile" "open $d/bom.md" "cmd stats" "await-stats" "begin-open $d/big.md" "expect-stats-panel —" "expect-preview 第 1 行" "expect-stats-panel —" "expect-stats-note 正在打开" \
  "stats-button recount" "expect-stats-panel —" "expect-stats-note 正在打开" "await-open 1" "expect-stats-panel —" "expect-stats-note 重新统计" "stats-button recount" "await-stats" "expect-stats-panel $large"
run "opening while it counts" "open $d/big.md" "begin-stats" "begin-open $d/big.md" "expect-preview 第 1 行" "expect-stats-panel —" "await-open 1" "pause 1500" "expect-stats-panel —" "expect-idle"
run "opening given up" "open $d/bom.md" "cmd stats" "await-stats" "begin-open $d/big.md" "expect-preview 第 1 行" "key escape" "await-open 0" "expect-stats-panel —" \
  "expect-stats-note 重新统计" "stats-button recount" "await-stats" "expect-stats-panel 4|3|21|3|41|UTF-8（有 BOM）|CRLF"
run "from the menu, by keyboard" "type a" "saveas $d/k.md" "type b" "menu-item 文档统计(&U)…" "await-stats" "panel-focus recount" "panel-key tab" "panel-focus close" "panel-key tab" "panel-focus recount" \
  "panel-key ctrl+s" "expect-dirty 0" "expect-panels 1" "type c" "expect-stats-panel —" "panel-key enter" "await-stats" "expect-stats-panel 0|1|3|1|3|UTF-8|LF" "panel-key esc" "expect-panels 0"
run "on the screen" "expect-panel-on-screen"
echo 'PASS: statistics: numbers, edits, saving, search, one panel, large files, cancelling'
