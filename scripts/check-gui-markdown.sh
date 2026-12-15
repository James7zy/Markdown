#!/usr/bin/env bash
# Inspect an unsaved Markdown snapshot in the actual packaged application. Wine + Xvfb only.
set -euo pipefail
test -f "$EXE"
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-test.XXXXXX")
trap 'rm -rf "$work"' EXIT
dir="C:/$(basename "$work")"
mkdir "$work/test-local"
# Same 2 x 2 fixture as tests/unit/test_raster.cpp.
base64 -d >"$work/图 片.png" <<'PNG'
iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAACXBIWXMAAAAAAAAAAQCEeRdzAAAAFUlEQVR4nGP4z8DwHwgbGEA0EP8HADjeBnv9zx+GAAAAAElFTkSuQmCC
PNG
printf '原文' >"$work/笔记.md"
cat >"$work/check.txt" <<CASE
open $dir/笔记.md
expect-markdown
key ctrl+end
clip \n\n# 标题\n\n[链接](https://example.org) ![图](图%20片.png) ![远程](https://example.org/x.png) ![缺失](gone.png)
cmd paste
expect-dirty 1
expect-markdown h1 inactive 2x2=ffff0000 blocked unavailable
expect-dirty 1
cmd undo
expect-dirty 0
expect-text 原文
expect-markdown
quit
CASE
run_case() {
  : >"$work/result.log"
  timeout 45s "$WINE" "$EXE" --self-test "$dir/check.txt" "$dir/result.log"
}
run_case || { cat "$work/result.log"; exit 1; }
grep -Fxq 'PASS: 13 steps, 0 failed' "$work/result.log"
printf '原文' | cmp - "$work/笔记.md"
# The same script must fail for an incorrect first pixel.
sed -i 's/2x2=ffff0000/2x2=ff0000ff/' "$work/check.txt"
rc=0
run_case || rc=$?
test "$rc" = 1
grep -q '^FAIL expect-markdown .* :: got h1 inactive 2x2=ffff0000 blocked unavailable' "$work/result.log"
printf '原文' | cmp - "$work/笔记.md"
echo 'PASS: unsaved Markdown, local PNG pixel, inactive link, placeholders, undo and negative control'
