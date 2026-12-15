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
printf 'bad' >"$work/bad.png"
printf '原文' >"$work/笔记.md"
cat >"$work/check.txt" <<CASE
new
clip ## 草稿\n\n![未保存](local.png) [链接](https://example.org)
cmd paste
expect-markdown h2 unavailable inactive
expect-dirty 1
cmd undo
expect-dirty 0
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
key ctrl+end
clip \n\n![越界](../outside.png) ![无效](a%.png) ![类型](x.bmp) ![损坏](bad.png) ![正常](图%20片.png)\n\n### 末尾
cmd paste
expect-markdown blocked blocked blocked image-error 2x2=ffff0000 h3
cmd undo
expect-dirty 0
expect-text 原文
quit
CASE
run_case() {
  : >"$work/result.log"
  timeout 45s "$WINE" "$EXE" --self-test "$dir/check.txt" "$dir/result.log"
}
run_case || { cat "$work/result.log"; exit 1; }
grep -Fxq 'PASS: 27 steps, 0 failed' "$work/result.log"
printf '原文' | cmp - "$work/笔记.md"
# The same script must fail for an incorrect first pixel.
sed -i 's/h1 inactive 2x2=ffff0000/h1 inactive 2x2=ff0000ff/' "$work/check.txt"
rc=0
run_case || rc=$?
test "$rc" = 1
grep -q '^FAIL expect-markdown .* :: got h1 inactive 2x2=ffff0000 blocked unavailable' "$work/result.log"
printf '原文' | cmp - "$work/笔记.md"
echo 'PASS: unsaved Markdown, local PNG pixel, inactive link, per-image placeholders, undo and negative control'
