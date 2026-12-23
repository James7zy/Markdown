#!/usr/bin/env bash
# The compact window in the actual packaged application (MKD-46 0.1.6 C2): the collapsed menu bar, the status
# bar's mode entry, the outline, the dark theme and a DPI change. From 192 to 144 DPI only the DPI changes, not
# the size, so the frame is right only if the program itself asks for a paint. Wine + Xvfb only.
set -euo pipefail
test -f "$EXE"
work=$(mktemp -d "$WINEPREFIX/drive_c/markdow-compact.XXXXXX")
trap 'rm -rf "$work"' EXIT
dir="C:/$(basename "$work")"
printf '# 首\n\n正文\n\n## 节\n\n末\n' >"$work/笔记.md"
cp "$work/笔记.md" "$work/before.md"
cat >"$work/check.txt" <<CASE
open $dir/笔记.md
expect-menu-bar 0
menu-key v
expect-menu-seen bar
expect-menu-popup 2
expect-menu-bar 0
expect-status-left 源码
click-status left
await-reading
expect-mode reading
expect-status-left 阅读 · 只读
click-status left
expect-mode source
outline down return
expect-outline *首|  节
expect-caret 15
theme dark
expect-theme dark
theme light
expect-theme light
dpi 192
dpi 144
expect-frame
expect-status-fit
dpi 96
expect-frame
expect-dirty 0
quit
CASE
run_case() {
  : >"$work/result.log"
  timeout 60s "$WINE" "$EXE" --self-test "$dir/check.txt" "$dir/result.log"
}
run_case || { cat "$work/result.log"; exit 1; }
grep -Fxq 'PASS: 28 steps, 0 failed' "$work/result.log"
cmp "$work/before.md" "$work/笔记.md"
# The same script must fail for a wrong heading.
sed -i 's/^expect-outline .*/expect-outline *首|  错/' "$work/check.txt"
rc=0
run_case || rc=$?
test "$rc" = 1
grep -q '^FAIL expect-outline \*首|  错 :: outline is' "$work/result.log"
cmp "$work/before.md" "$work/笔记.md"
echo 'PASS: collapsed menu bar, status entry, outline, theme, DPI change and negative control'
