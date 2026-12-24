#!/usr/bin/env bash
# Writing aids, pictures and settings in the actual packaged application (MKD-46 0.1.7 C2). Wine + Xvfb only.
set -euo pipefail
test -f "$EXE"
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-writing.XXXXXX")
trap 'rm -rf "$work"' EXIT
dir="C:/$(basename "$work")"
mkdir "$work/图 库" "$work/文档"
# Same 2 x 2 fixture as tests/unit/test_raster.cpp.
base64 -d >"$work/图 库/图 (1).png" <<'PNG'
iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAACXBIWXMAAAAAAAAAAQCEeRdzAAAAFUlEQVR4nGP4z8DwHwgbGEA0EP8HADjeBnv9zx+GAAAAAElFTkSuQmCC
PNG
cat >"$work/first.txt" <<CASE
new
type - [x] 甲
enter
expect-text - [x] 甲\n- [ ] 
type (乙
expect-text - [x] 甲\n- [ ] (乙)
key home
tab
expect-text - [x] 甲\n    - [ ] (乙)
tab shift
key ctrl+end
menu-item 插入代码块(&K)\tCtrl+Shift+K
expect-text - [x] 甲\n- [ ] (乙)\n  \`\`\`\n  \n  \`\`\`
cmd undo
saveas $dir/文档/笔记.md
key ctrl+end
drop - $dir/图 库/图 (1).png
expect-text - [x] 甲\n- [ ] (乙)![图 (1)](assets/图%20%281%29.png)
cmd save
expect-numbers 1|*2
reading
expect-figures 1 2x2
reading
menu-item 行号(&N)
expect-numbers none
expect-setting LineNumbers 0
keep-settings
quit
CASE
cat >"$work/second.txt" <<CASE
open $dir/文档/笔记.md
expect-numbers none
expect-format [x]|dim
expect-format 乙|plain
menu-item 恢复默认设置(&F)
expect-numbers *1|2
expect-no-settings
quit
CASE
run_case() {
  : >"$work/result.log"
  timeout 60s "$WINE" "$EXE" --self-test "$dir/$1.txt" "$dir/result.log"
}
for part in first second; do
  run_case $part || { cat "$work/result.log"; exit 1; }
  grep -q '^PASS: [0-9]* steps, 0 failed' "$work/result.log"
done
cmp "$work/图 库/图 (1).png" "$work/文档/assets/图 (1).png"
printf -- '- [x] 甲\n- [ ] (乙)![图 (1)](assets/图%%20%%281%%29.png)' | cmp - "$work/文档/笔记.md"
# The same script must fail for one wrong number.
sed -i 's/^expect-numbers \*1|2$/expect-numbers *1|3/' "$work/second.txt"
rc=0
run_case second || rc=$?
test "$rc" = 1
grep -q '^FAIL expect-numbers \*1|3 ::' "$work/result.log"
echo 'PASS: colours, list, indent, pair, code block, dropped picture, line numbers, settings over a restart and negative control'
