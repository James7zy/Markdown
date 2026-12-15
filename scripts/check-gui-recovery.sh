#!/usr/bin/env bash
# Shared by GUI and package checks under Xvfb. All scripts use the same private recovery root.
set -euo pipefail
work=$1/restart
win=$2/restart
mkdir -p "$work/test-local"
dir=$work/test-local/markdow/recovery
app=
trap 'if [[ -n $app ]]; then kill -KILL "$app" 2>/dev/null || true; fi' EXIT
fail() { echo "FAIL recovery $*"; exit 1; }
run_case() {
  local name=$1
  cat >"$work/$name.txt"
  timeout 40s "$WINE" "$EXE" --self-test "$win/$name.txt" "$win/$name.log" || {
    cat "$work/$name.log"; fail "$name"; }
  grep -q '^PASS:' "$work/$name.log" || fail "$name missing log"
}
count() {
  local files=()
  shopt -s nullglob
  files=("$dir"/*.mkdr "$dir"/*.part)
  [[ $1 -eq ${#files[@]} ]] || fail "expected $1 drafts, found ${#files[@]}"
}
# Wait until an edit has been processed, then terminate the application outside its own code.
crash() {
  cat >"$work/crash.txt"
  printf 'pause 60000\n' >>"$work/crash.txt"
  : >"$work/crash.log"
  "$WINE" "$EXE" --self-test "$win/crash.txt" "$win/crash.log" &
  app=$!
  for ((i=0; i<300; ++i)); do
    if grep -q '^ok   expect-dirty 1' "$work/crash.log"; then break; fi
    sleep 0.05
  done
  grep -q '^ok   expect-dirty 1' "$work/crash.log" || { cat "$work/crash.log"; fail 'writer did not reach edit'; }
  if grep -q "^FAIL" "$work/crash.log"; then cat "$work/crash.log"; fail "writer failed"; fi
  kill -KILL "$app"
  wait "$app" 2>/dev/null || true
  app=
  count 1
}
printf '\xef\xbb\xbfbase\r\n' >"$work/original.md"
crash <<CASE
start-recovery
open $win/original.md
key ctrl+end
type 甲🙂
cmd undo
cmd redo
answer no
expect-open-fails $win/missing.md
expect-endsession 1
answer cancel
new
expect-dirty 1
CASE
printf '\xef\xbb\xbfbase\r\n' | cmp - "$work/original.md"
printf 'external' >"$work/original.md"
records=("$dir"/*.mkdr)
partial=${records[0]%.mkdr}.part
printf incomplete >"$partial"
# The packaged EXE also runs this suite in a fresh directory without the GUI fixtures.
python3 -c 'import sys; sys.stdout.buffer.write(("预览 abc\r\n" * 120000 + "tail").encode())' >"$work/preview.md"
run_case queued <<CASE
answer cancel
begin-open $win/preview.md
start-recovery
expect-no-message
expect-preview 预览 abc
await-open 1
expect-message 已变化
expect-title preview.md - markdow
CASE
count 2
run_case later <<CASE
answer cancel
start-recovery
expect-message 已变化
expect-message 可能缺少最近的修改
expect-dirty 0
CASE
count 2
printf incomplete | cmp - "$partial"
run_case recover <<CASE
answer cancel
start-recovery
answer yes
cmd recover
expect-message 可能缺少最近的修改
expect-text ﻿base\r\n甲🙂
expect-dirty 1
expect-title *恢复副本 - markdow
cmd save
expect-message 另存为
expect-save-fails $win/original.md
expect-message 其他位置
type 新
answer no
begin-open $win/preview.md
expect-preview 预览 abc
key escape
await-open 0
expect-text ﻿新base\r\n甲🙂
expect-dirty 1
answer cancel
cmd recover
expect-message 没有待恢复
CASE
count 1
run_case save <<CASE
answer yes
start-recovery
expect-text ﻿新base\r\n甲🙂
saveas $win/copy.md
expect-dirty 0
answer cancel
cmd recover
expect-message 没有待恢复
CASE
count 0
printf 'external' | cmp - "$work/original.md"
printf '\xef\xbb\xbf新base\r\n甲🙂' | cmp - "$work/copy.md"
crash <<CASE
start-recovery
type A中
expect-dirty 1
CASE
truncate -s -1 "$dir"/*.mkdr
run_case prefix <<CASE
answer cancel
start-recovery
expect-message 截断
answer yes
cmd recover
expect-text A
expect-dirty 1
answer no
new
expect-dirty 0
CASE
count 0
crash <<CASE
start-recovery
type D
expect-dirty 1
CASE
run_case decline <<CASE
answer no
start-recovery
expect-message 永久删除
CASE
count 1
run_case forget <<CASE
answer no-yes
start-recovery
expect-dirty 0
CASE
count 0
crash <<CASE
start-recovery
type 猫🙂猫🙂
replace-all 猫🙂|海🌊
expect-text 海🌊海🌊
expect-dirty 1
CASE
run_case replaced <<CASE
answer yes
start-recovery
expect-text 海🌊海🌊
expect-title *恢复副本 - markdow
answer no
new
CASE
count 0
run_case leave <<CASE
start-recovery
type draft
answer cancel
expect-close 0
expect-dirty 1
answer no
expect-close 1
CASE
count 0
mv "$work/test-local" "$work/data"
printf blocked > "$work/test-local"
run_case failure <<CASE
start-recovery
expect-message 无法访问
type rescue
expect-message 草稿写入失败
expect-dirty 1
expect-text rescue
saveas $win/rescue.md
expect-dirty 0
CASE
printf rescue | cmp - "$work/rescue.md"
rm "$work/test-local"
mv "$work/data" "$work/test-local"
printf damaged > "$dir/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.mkdr"
run_case bad <<CASE
start-recovery
expect-message 无法恢复
expect-dirty 0
CASE
count 1
echo 'PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As'
