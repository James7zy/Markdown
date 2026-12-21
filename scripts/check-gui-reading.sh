#!/usr/bin/env bash
# Reading mode in the actual packaged application (MKD-46 0.1.5 B2): a saved document's reading view with a
# table and a local picture, then a relative link to another document and its heading. Wine + Xvfb only.
set -euo pipefail
test -f "$EXE"
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-read.XXXXXX")
trap 'rm -rf "$work"' EXIT
dir="C:/$(basename "$work")"
# Same 2 x 2 fixture as tests/unit/test_raster.cpp.
base64 -d >"$work/图 片.png" <<'PNG'
iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAACXBIWXMAAAAAAAAAAQCEeRdzAAAAFUlEQVR4nGP4z8DwHwgbGEA0EP8HADjeBnv9zx+GAAAAAElFTkSuQmCC
PNG
printf '# 另一篇\n\n## 小节\n\n正文\n' >"$work/other.md"
printf '# 标题\n\n**粗** [节](other.md#小节)\n\n| a | b |\n|---|--:|\n| 1 | 22 |\n\n![图](图%%20片.png)\n' >"$work/笔记.md"
cp "$work/笔记.md" "$work/before.md"
cat >"$work/check.txt" <<CASE
open $dir/笔记.md
reading
expect-mode reading
expect-title 笔记.md - 阅读模式 - markdow
expect-shown 标题\n\n粗 节\n\na |  b\n--+---\n1 | 22\n\n[图]\n
expect-figures 1 2x2
ctrl-click 节
await-reading
expect-title other.md - 阅读模式 - markdow
expect-caret-at 小节
reading
expect-mode source
expect-text # 另一篇\n\n## 小节\n\n正文\n
expect-dirty 0
quit
CASE
run_case() {
  : >"$work/result.log"
  timeout 60s "$WINE" "$EXE" --self-test "$dir/check.txt" "$dir/result.log"
}
run_case || { cat "$work/result.log"; exit 1; }
grep -Fxq 'PASS: 15 steps, 0 failed' "$work/result.log"
cmp "$work/before.md" "$work/笔记.md"
# The same script must fail for a wrong picture size.
sed -i 's/^expect-figures 1 2x2$/expect-figures 1 3x3/' "$work/check.txt"
rc=0
run_case || rc=$?
test "$rc" = 1
grep -q '^FAIL expect-figures 1 3x3 :: drew 1 2x2' "$work/result.log"
cmp "$work/before.md" "$work/笔记.md"
echo 'PASS: reading view, table, local picture, relative link with heading and negative control'
