#!/usr/bin/env bash
# GUI smoke test under Wine + Xvfb (spec MKD-52 G1–G3, ADR-0005 §7): cross-builds markdow.exe, runs its
# scripted --self-test against real window messages and saves screenshots to build-win/gui-shots/.
# Functional evidence only: Wine cannot prove IME, DPI or Windows font rendering (Verification Gap).
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/windows-env.sh
TC=${MARKDOW_TOOLCHAIN:-$HOME/.local/opt/markdow-toolchain}
XVFB=$TC/root/usr/bin/Xvfb
[[ -x "$XVFB" ]] || { echo "FAIL: Xvfb missing; run scripts/bootstrap-toolchain.sh" >&2; exit 1; }
fail() { echo "FAIL: $*" >&2; exit 1; }

scripts/build-windows.sh >/dev/null
scripts/build.sh >/dev/null  # host markdow-bench generates the large fixture
EXE=build-win/markdow.exe
[[ -f $EXE ]] || fail "markdow.exe not built"

# G3: the GUI imports only system DLLs.
allowed='^(KERNEL32|USER32|GDI32|ADVAPI32|SHELL32|OLE32|COMDLG32|IMM32|D2D1|DWRITE|DWMAPI|UXTHEME|PSAPI|msvcrt|api-ms-win-crt-[a-z0-9-]+)\.dll$'
shopt -s nocasematch
while read -r dll; do
  [[ "$dll" =~ $allowed ]] || fail "markdow.exe imports $dll"
done < <(x86_64-w64-mingw32-objdump -p "$EXE" | sed -n 's/^\s*DLL Name: //p')
shopt -u nocasematch

# A separate prefix for GUI runs, one per checkout so parallel worktrees never share a prefix or its
# wineserver (the EXIT trap kills it); user32 needs zlib1.dll from system32 (WINEDLLPATH is not enough).
export WINEPREFIX=${GUI_WINEPREFIX:-$(realpath -m build-win/wineprefix-gui)}
if [[ ! -d "$WINEPREFIX/drive_c/windows/system32" ]]; then
  "$WINE" wineboot -i >/dev/null 2>&1 || true
fi
cp -f "$TC/root/usr/x86_64-w64-mingw32/lib/zlib1.dll" "$WINEPREFIX/drive_c/windows/system32/"

DISPLAY_NUM=${GUI_DISPLAY:-97}
"$XVFB" ":$DISPLAY_NUM" -screen 0 1280x800x24 -screen 1 1024x560x24 -nolisten tcp >/dev/null 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null || true; "$TC/root/usr/lib/wine/wineserver" -k 2>/dev/null || true' EXIT
export DISPLAY=:$DISPLAY_NUM
sleep 1

set_dpi() {  # read when the wineserver starts, so end it
  "$WINE" reg add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d "$1" /f >/dev/null 2>&1
  "$TC/root/usr/lib/wine/wineserver" -k 2>/dev/null || true
}
set_dpi 96  # a run interrupted during the 125% check below leaves 120 behind

# Fixtures in a fresh directory that Wine sees as a Windows path.
work=$(mktemp -d "${TMPDIR:-/tmp}/markdow-gui.XXXXXX")
mkdir -p "$work/out"
printf '# 另一篇\n\n## 小节\n\n正文\n' > "$work/out/other.md"  # MKD-23 4b relative link target
printf '\xff\xfe#\x00 \x00' > "$work/out/utf16.md"  # a link target the editor refuses
python3 - "$work/out/pic.png" <<'PNG'  # MKD-23 reading pictures: a 64 x 48 gradient
import struct, sys, zlib
w, h = 64, 48
rows = b"".join(b"\0" + b"".join(bytes((x * 4, y * 5, 160, 255)) for x in range(w)) for y in range(h))
chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                              + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
PNG
printf 'bad' > "$work/out/bad.png"
mkdir "$work/blocked" && printf 'mine' > "$work/blocked/assets"  # MKD-76: a file where the directory should be
python3 - "$work/out" <<'PNG'  # gate-2 fixtures: a tall, a wide and a 32 MiB picture of one colour
import struct, sys, zlib
def png(path, w, h):
    rows = (b"\0" + bytes((40, 120, 200, 255)) * w) * h
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(rows, 1)) + chunk(b"IEND", b""))
png(sys.argv[1] + "/tall.png", 16, 2000)
png(sys.argv[1] + "/wide.png", 4096, 64)
png(sys.argv[1] + "/big.png", 4096, 2048)
PNG
mkdir "$work/drop" "$work/照 片"  # MKD-76b: picture files outside the document's directory
cp "$work/out/pic.png" "$work/照 片/猫 (1).PNG" && cp "$work/out/wide.png" "$work/照 片/b.png" && cp "$work/out/big.png" "$work/照 片/"
printf 'MKD' > "$work/照 片/fake.jpg"
head -c 9437184 /dev/zero > "$work/照 片/huge.png"
python3 - "$work/照 片" <<'PNG'  # one with damaged pixels, one of a pixel row over the limit
import struct, sys, zlib
def png(path, w, h, data):
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 1, 0, 0, 0, 0))
                           + chunk(b"IDAT", data) + chunk(b"IEND", b""))
png(sys.argv[1] + "/torn.png", 8, 8, b"no pixels")
png(sys.argv[1] + "/wide.jpeg", 4096, 2049, zlib.compress(bytes(513 * 2049)))
PNG
python3 -c "import sys; sys.stdout.write('# 开头\\n\\n' + 'plain paragraph text with more words here ok\\n\\n' * 100000 + '## 小节\\n\\n尾\\n')" \
  > "$work/out/big2.md"  # large enough that a cancelled view is still running when the next one starts
# Stable-source fixtures
# MKD-57 fixtures
python3 - "$work" <<'FIX'
from pathlib import Path
import sys
root = Path(sys.argv[1])
data = ("预览 abc\r\n" * 120000 + "tail").encode()
for name in ("preview", "truncate", "invalid"):
    (root / (name + ".md")).write_bytes(data + (b"\xc0" if name == "invalid" else b""))
FIX
# End MKD-57 fixtures
printf 'a\r\n中\n' > "$work/source.md"
head -c 9437184 /dev/zero | tr '\0' x > "$work/nine.md"  # MKD-23: over the 8 MiB reading limit
printf 'destination' > "$work/target.md"
printf '%1048575s中\r\nend' '' > "$work/large-source.md"
{ printf E; cat "$work/large-source.md"; } > "$work/expected.md"
# End fixtures
printf 'old' > "$work/external.md"
printf 'leave' > "$work/existing.md"
printf 'a\r\nb\r\n' > "$work/crlf.md"
printf '\xff\xfeh\x00i\x00' > "$work/utf16.md"
printf '\xef\xbb\xbforiginal\n' > "$work/bom-head.md"
printf '\xef\xbb\xbf中\r\na\n' > "$work/bom.md"
printf 'ok\xc0\xaf' > "$work/bad.md"
printf '\x00\x00\xfe\xff' > "$work/utf32.md"
printf '%65536s\0' '' > "$work/tail.bin"
printf 'text\x00more' > "$work/binary.bin"
python3 -c "import sys; sys.stdout.write('a' * 70000 + '\\n' + '中' * 30000 + '\\nend\\n')" > "$work/long.md"
build/markdow-bench gen --out "$work/gen" --size 100m --seed 5 >/dev/null
mv "$work/gen/doc-100m-s5.md" "$work/big.md"
# Forward slashes: the script language uses backslash escapes, and Windows APIs accept "/".
wdir=$("$WINE" winepath -w "$work" 2>/dev/null | tr -d '\r' | tr '\\' '/')
sed "s|@DIR@|$wdir|g" scripts/gui-selftest.txt > "$work/script.txt"

shots=build-win/gui-shots
rm -rf "$shots" && mkdir -p "$shots"
log="$work/log.txt"
: > "$log"
"$WINE" reg delete 'HKCU\Software\markdow-self-test' /f >/dev/null 2>&1 || true  # left by a run that was stopped
"$WINE" "$EXE" --self-test "$("$WINE" winepath -w "$work/script.txt" | tr -d '\r')" \
  "$("$WINE" winepath -w "$log" | tr -d '\r')" >/dev/null 2>&1 &
APP=$!
taken=""
deadline=$((SECONDS + ${GUI_TIMEOUT:-300}))
while kill -0 $APP 2>/dev/null; do  # take a screenshot whenever the script announces one
  if ((SECONDS > deadline)); then  # a crash shows Wine's error dialog and never exits
    kill $APP 2>/dev/null || true
    fail "self-test timed out (crashed?) after: $(tr -d '\r' < "$log" | tail -n1)"
  fi
  while read -r name; do
    [[ " $taken " == *" $name "* ]] && continue
    xwd -root -silent -display ":$DISPLAY_NUM" > "$shots/$name.xwd" && taken+=" $name"
    python3 scripts/xwd2png.py "$shots/$name.xwd" "$shots/$name.png" 2>/dev/null && rm -f "$shots/$name.xwd" || true
  done < <(sed -n 's/^shot \([a-z0-9-]*\)$/\1/p' "$log")
  sleep 0.3
done
wait $APP && rc=0 || rc=$?
tr -d '\r' < "$log" | grep -v '^ok ' || true
summary=$(tr -d '\r' < "$log" | tail -n1)
[[ $rc -eq 0 && "$summary" == PASS:* ]] || fail "self-test rc=$rc: $summary"
cmp "$work/preview.md" "$work/out/complete.md" || fail "incomplete open"
cmp -s "$work/expected.md" "$work/out/recovered.md" || fail "Save As lost original bytes after external truncate"
EXE="$EXE" bash scripts/check-gui-recovery.sh "$work" "$wdir"
EXE="$EXE" bash scripts/check-gui-crash.sh "$work" "$wdir"
EXE="$EXE" bash scripts/check-gui-open-once.sh
EXE="$EXE" bash scripts/check-gui-new-windows.sh
EXE="$EXE" bash scripts/check-gui-many-files.sh
EXE="$EXE" bash scripts/check-gui-places.sh
EXE="$EXE" bash scripts/check-gui-stats.sh
python3 - "$shots/dark.png" "$shots/light.png" <<'PY' || fail "a theme screenshot has the wrong background"  # MKD-73d: what is on screen, not just the brushes
import sys
from PIL import Image
def shares(path):
    h = Image.open(path).convert("L").crop((40, 60, 940, 680)).histogram()
    return sum(h[20:50]) / (900 * 620), sum(h[230:]) / (900 * 620)
(dd, dl), (ld, ll) = shares(sys.argv[1]), shares(sys.argv[2])
print(f"dark shot: {dd:.2f} dark, {dl:.3f} light; light shot: {ld:.3f} dark, {ll:.2f} light")
sys.exit(not (dd > 0.8 and dl < 0.02 and ll > 0.8 and ld < 0.02))
PY
python3 - "$shots/source-colours.png" "$shots/source-selection.png" <<'PY' || fail "a code background is not drawn, or drawn over the selection"  # MKD-74b
import sys
from PIL import Image
def counts(path):  # the code background and the selection colour, in the text area
    p = list(Image.open(path).convert("RGB").crop((5, 31, 1000, 690)).getdata())
    return p.count((0xF5, 0xF5, 0xF5)), p.count((0xAD, 0xD1, 0xFF))
(back, none), (rest, selected) = counts(sys.argv[1]), counts(sys.argv[2])
print(f"code background {back} px, {rest} px with one code span selected; selection {none} and {selected} px")
sys.exit(not (back > 500 and none == 0 and selected > 200 and 200 < rest < back - 200))
PY
python3 - "$shots/line-numbers.png" <<'PY' || fail "line numbers, text or caret are drawn in the wrong place"  # MKD-74c: everything is selected
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB")
grey = im.convert("L")
def ink(x0, x1, row, below):  # pixels darker than that in one of the 21.8 px rows; the window starts at 4, 30
    top = 30 + round(row * 21.79)
    return [(x, y - top) for y in range(top, top + 21) for x in range(x0, x1) if grey.getpixel((x, y)) < below]
selected = sum(im.getpixel((x, y)) == (0xAD, 0xD1, 0xFF) for x in range(5, 36) for y in range(31, 690))
ok = selected == 0
for row in range(3):  # one digit, right-aligned, level with its text; dark on the caret's line only
    n = ink(5, 36, row, 0xB0)
    ok &= bool(n) and min(x for x, _ in n) >= 24 and max(x for x, _ in n) <= 33
    ok &= bool(n) and min(y for _, y in n) >= 4 and max(y for _, y in n) <= 18
    ok &= bool(ink(5, 36, row, 0x50)) == (row == 2)
first = min((x for x, _ in ink(5, 200, 0, 0x60)), default=0)
column = [x for x, _ in ink(5, 200, 2, 0x10)]
caret = max((x for x in set(column) if column.count(x) >= 18), default=0)  # after the third line's text
print(f"numbers: {selected} px selected; first character at {first}, caret at {caret}")
sys.exit(not (ok and 38 <= first <= 46 and 86 <= caret <= 100))
PY
python3 - "$shots/reading-width.png" "$shots/line-spacing.png" <<'PY' || fail "the reading text is not centred, or the spaced rows are not even"  # MKD-78b: everything is selected
import sys
from PIL import Image
sel = (0xAD, 0xD1, 0xFF)
im = Image.open(sys.argv[1]).convert("RGB")
xs = [x for x in range(5, 1000) if any(im.getpixel((x, y)) == sel for y in range(32, 100))]
print(f"reading text selected from {xs[0]} to {xs[-1]}" if xs else "nothing selected")
ok = bool(xs) and abs(xs[0] - 267) <= 1
im = Image.open(sys.argv[2]).convert("RGB")
rows = [y for y in range(31, 690) if im.getpixel((41, y)) == sel or im.getpixel((40, y)) == sel]
print(f"selected rows {rows[0]} to {rows[-1]}, {len(rows)} of them" if rows else "no rows")
ok &= bool(rows) and rows[0] <= 32 and rows[-1] >= 30 + 4.5 * 32.6 and len(rows) >= (rows[-1] - rows[0]) * 0.85
grey = im.convert("L")
for r in (1, 3):  # an empty line's number: in the middle of its 32.6 px row, not at the top or the bottom
    top = 30 + r * 32.58
    ys = [y - top for y in range(round(top), round(top + 32)) for x in range(5, 36) if grey.getpixel((x, y)) < 0xB0]
    print(f"number {r + 1} from {min(ys):.1f} to {max(ys):.1f}" if ys else "no number")
    ok &= bool(ys) and 9.5 <= min(ys) <= 14 and 19 <= max(ys) <= 23.5
ys = [y - 30 - 4 * 32.58 for y in range(round(30 + 4 * 32.58), round(30 + 5 * 32.58)) for x in range(41, 54) if grey.getpixel((x, y)) < 0x60]
print(f"text from {min(ys):.1f} to {max(ys):.1f}" if ys else "no text")
ok &= bool(ys) and 8 <= min(ys) and max(ys) <= 26
sys.exit(not ok)
PY
python3 - "$shots/number-baseline.png" <<'PY' || fail "a line number is not level with its text"  # MKD-78c: each line starts with its number
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("L")
def runs(x0, x1):  # the last pixel row of each digit
    ink = [any(im.getpixel((x, y)) < 0xA0 for x in range(x0, x1)) for y in range(31, 110)]
    return [31 + i for i in range(len(ink) - 1) if ink[i] and not ink[i + 1]]
numbers, text = runs(5, 40), runs(46, 55)
print(f"numbers end at {numbers}, the same digits in the text at {text}")
sys.exit(not (len(numbers) == len(text) == 3 and all(abs(a - b) <= 1 for a, b in zip(numbers, text))))
PY
# MKD-73d: the first window on a small screen at 100% and on the usual one at 125% (120 DPI).
started() {  # <screen> <dpi> <width> <height>
  "$TC/root/usr/lib/wine/wineserver" -k 2>/dev/null || true
  export DISPLAY=:$DISPLAY_NUM.$1
  set_dpi "$2"
  printf 'expect-initial-window %s %s\n' "$3" "$4" > "$work/start.txt"
  : > "$work/start.log"
  timeout 60 "$WINE" "$EXE" --self-test "$wdir/start.txt" "$wdir/start.log" >/dev/null 2>&1 || true
  grep -q '^PASS: 1 steps' "$work/start.log" || start_failed="$start_failed screen $1 at $2 DPI: $(head -n1 "$work/start.log" | tr -d '\r');"
}
start_failed=
started 1 96 1000 560
started 0 120 1250 800
started 0 96 1000 720  # also puts the prefix back to 96 DPI
export DISPLAY=:$DISPLAY_NUM
[[ -z "$start_failed" ]] || fail "first window:$start_failed"
echo "PASS: first window on a small screen, at 125% and at 100%"
# MKD-78a: what one process saves, the next one starts with, before its window shows; damaged values are ignored.
DESKTOP=()  # or a virtual desktop: without a window manager Wine cannot maximize
EXE_WIN=$("$WINE" winepath -w "$(realpath "$EXE")" 2>/dev/null | tr -d '\r')
run_settings() {  # <name> <steps...>: one process
  printf '%s\n' "${@:2}" > "$work/settings.txt"
  : > "$work/settings.log"
  timeout 60 "$WINE" "${DESKTOP[@]}" "$EXE_WIN" --self-test "$wdir/settings.txt" "$wdir/settings.log" >/dev/null 2>&1 || true
  # In a desktop that is open already, explorer does not wait for the program.
  for _ in $(seq $((${#DESKTOP[@]} * 60))); do grep -qE '^(PASS|FAIL): ' "$work/settings.log" && break; sleep 0.25; done
  grep -q '^PASS: ' "$work/settings.log" || fail "settings, $1: $(grep -m3 '^FAIL' "$work/settings.log" | tr -d '\r' | tr '\n' ' ')"
}
run_settings "save" "cmd theme-dark" "cmd wrap" "cmd numbers" "cmd zoomin" "cmd zoomin" \
  "cmd spacing-150" "cmd width-80" "source-font DejaVu Sans Mono" "reading-font DejaVu Sans" "keep-settings"
run_settings "restart" "expect-no-flash" "expect-restyled 1" "expect-theme dark" "expect-menu-theme dark" "expect-menu-check wrap 0" \
  "expect-menu-check numbers 0" "type a" "expect-numbers none" "expect-drawn-font a|DejaVu Sans Mono" "expect-font-size 17" "cmd theme-light" \
  "expect-menu-spacing 150" "expect-menu-width 80" "cmd wrap" "wrap-anyway 1" \
  "expect-source-font DejaVu Sans Mono" "expect-reading-font DejaVu Sans" \
  "reading" "expect-text-box 80" "keep-settings"
run_settings "restart after a change" "expect-restyled 1" "expect-theme light" "expect-font-size 17" "setting Theme 7" \
  "setting Wrap yes" "setting LineNumbers 2" "setting FontSize 500" \
  "setting LineSpacing 130" "setting ReadingWidth 61" \
  "setting SourceFont DejaVu Sans" "setting ReadingFont No Such Font" "keep-settings"
run_settings "damaged values" "type a" "expect-source-font default" "expect-reading-font default" \
  "expect-stored-font ReadingFont No Such Font" "expect-menu-theme system" "expect-theme light" "expect-menu-check wrap 1" \
  "expect-menu-check numbers 1" "expect-font-size 15" "expect-menu-spacing 100" "expect-menu-width 0" "setting Theme 2" "setting FontSize 5" "setting LineNumbers 0" "keep-settings"
run_settings "one damaged value" "expect-theme dark" "expect-font-size 15" "expect-menu-check numbers 0" "setting FontSize 73" \
  "setting-bytes Wrap" "keep-settings"
run_settings "wrong type and limit" "expect-font-size 15" "expect-menu-check wrap 1" "cmd defaults" "keep-settings"
run_settings "defaults" "expect-no-settings" "expect-theme light" "expect-menu-check numbers 1" "expect-font-size 15"
# MKD-78d: the window's size and place, on this 1280 x 800 screen.
DESKTOP=(explorer /desktop=markdow,1280x800)
run_settings "window: first start, then moved" "expect-shown-in-place" "move-window 120 60 900 600" "keep-settings" "expect-close 1"
run_settings "window: back in its place" "expect-window 120 60 900 600" "expect-shown-in-place" "expect-zoomed 0" "show-window max" \
  "expect-zoomed 1" "keep-settings" "expect-close 1"
run_settings "window: maximized again" "expect-zoomed 1" "show-window normal" "expect-window 120 60 900 600" "show-window min" "keep-settings" "expect-close 1"
run_settings "window: not minimized" "expect-zoomed 0" "expect-window 120 60 900 600" "type a" "answer cancel" "move-window 200 100 800 500" "expect-close 0" \
  "expect-window 200 100 800 500" "keep-settings"
run_settings "window: a cancelled close saved nothing" "expect-window 120 60 900 600" "setting-window 1 96 3000 2000 3900 2600 0" "keep-settings"
run_settings "window: from a screen that is gone" "expect-window 380 200 900 600" "setting-window 1 192 100 40 1300 1040 0" "keep-settings"
run_settings "window: from a screen of 200%" "expect-window 100 40 600 500" "expect-shown-in-place" "setting-window 1 96 0 0 5000 5000 0" "keep-settings"
run_settings "window: larger than the screen" "expect-window 0 0 1280 800" "setting-window 2 96 120 60 1020 660 0" "keep-settings"
for bad in "setting-window 1 96 500 60 400 660 0" "setting-window 1 0 120 60 1020 660 0" "setting-window 1 961 120 60 1020 660 0" \
  "setting-window 1 96 120 60 1020 660 0 -1 0 0 0" "setting-window 1 96 120 60 1020 660 0 40 0 0 0" "setting-window 1 96 -2147483648 0 2147483647 600 0" "setting-bytes Window" "setting Window text"; do
  run_settings "window: damaged, before $bad" "expect-initial-window 1000 720" "expect-zoomed 0" "$bad" "keep-settings"
done
run_settings "window: damaged, the last one" "expect-initial-window 1000 720" "setting-window 1 96 120 60 1020 660 0" "keep-settings"
# A second window does not hide the first one, whatever the first one does meanwhile (gate-2 findings).
two_windows() {  # <name> <first: steps after the start> -- <second: steps>
  local name=$1 first=()
  shift
  while [[ "$1" != -- ]]; do first+=("$1"); shift; done
  shift
  printf '%s\n' "${first[@]}" "keep-settings" "pause 6000" > "$work/first.txt"
  : > "$work/first.log"
  timeout 60 "$WINE" "${DESKTOP[@]}" "$EXE_WIN" --self-test "$wdir/first.txt" "$wdir/first.log" >/dev/null 2>&1 &
  APP=$!
  for _ in $(seq 60); do grep -q '^ok   keep-settings' "$work/first.log" && break; sleep 0.25; done
  run_settings "window: $name" "$@"
  wait $APP || true
  grep -q '^PASS: ' "$work/first.log" || fail "window, the first of two: $name: $(grep -m1 '^FAIL' "$work/first.log")"
}
two_windows "beside the first, and closed unmoved" "expect-window 120 60 900 600" -- \
  "expect-window-beside 120 60 900 600" "keep-settings" "expect-close 1"
run_settings "window: no drift" "expect-window 120 60 900 600" "keep-settings"
two_windows "the first is minimized" "show-window min" -- "expect-window 120 60 900 600" "keep-settings"
two_windows "put aside, then maximized" "expect-window 120 60 900 600" -- \
  "expect-window-beside 120 60 900 600" "show-window max" "keep-settings" "expect-close 1"
run_settings "window: no drift from a maximized one" "expect-zoomed 1" "show-window normal" "expect-window 120 60 900 600" "keep-settings" "expect-close 1"
two_windows "put aside, then moved" "expect-window 120 60 900 600" -- "move-window 40 50 700 500" "keep-settings" "expect-close 1"
run_settings "window: where it was moved" "expect-window 40 50 700 500" "setting-window 1 96 0 0 640 800 0" "keep-settings"
two_windows "as high as the screen" "expect-window 0 0 640 800" -- "expect-window 30 0 640 800" "setting-window 1 96 -7 0 647 800 0 7 0 7 7" "keep-settings"
two_windows "snapped to the left, with Windows' border" "expect-window -7 0 654 800" -- "expect-window 30 0 654 800" \
  "setting-window 1 96 580 300 1280 800 0" "keep-settings"
two_windows "no room beside" "expect-window 580 300 700 500" -- "expect-window 0 0 700 500" "setting-window 1 96 100 60 1100 780 0" "keep-settings"
# The end of a session, and a DPI other than 96.
run_settings "window: a refused end of the session" "move-window 200 100 800 500" "end-session 0" "keep-settings"
run_settings "window: the end of a session" "expect-window 100 60 1000 720" "move-window 200 100 800 500" "end-session 1" "keep-settings"
run_settings "window: after it" "expect-window 200 100 800 500" "move-window 0 0 800 500" "dpi 144" "keep-settings" "expect-close 1"
run_settings "window: closed at 150%" "expect-window 0 0 800 507" "setting-window 1 96 120 60 1020 660 0" "keep-settings"
run_settings "window: defaults" "cmd defaults" "expect-window 120 60 900 600" "keep-settings"
run_settings "window: after the defaults" "expect-initial-window 1000 720" "cmd defaults"
DESKTOP=()
echo "PASS: the window's size and place over a restart"
# The program as users start it reads its own key, not the one of the self-test.
settings='HKCU\Software\markdow\Settings'
"$WINE" reg add "$settings" /v Theme /t REG_DWORD /d 2 /f >/dev/null 2>&1
"$WINE" "$EXE" >/dev/null 2>&1 &
APP=$!
dark=
for _ in $(seq 40); do
  sleep 0.5
  xwd -root -silent -display ":$DISPLAY_NUM" > "$work/normal.xwd" && python3 scripts/xwd2png.py "$work/normal.xwd" "$work/normal.png" 2>/dev/null || continue
  python3 -c 'import sys; from PIL import Image
p = list(Image.open(sys.argv[1]).convert("RGB").getdata()); sys.exit(p.count((0x1E, 0x1E, 0x1E)) < 400000)' "$work/normal.png" && dark=1 && break
done
kill $APP 2>/dev/null || true
wait $APP 2>/dev/null || true
"$WINE" reg delete "$settings" /f >/dev/null 2>&1 || true
[[ -n "$dark" ]] || fail "a normal start does not use the stored theme"
echo "PASS: settings over a restart, damaged settings, and defaults"
echo "screenshots:$taken (in $shots)"
rm -rf "$work"
echo "PASS: GUI self-test under Wine"
