#!/usr/bin/env bash
# Acceptance on real Windows (MKD-86): the unit tests, the GUI self-test and the checks with several processes, natively in the Windows 11 VM.
# PASS as the last line, exit 0: everything passed. "FAIL: ...", exit 1: something failed.
# "NOT RUN: ...", exit 2: the VM could not be used, which is no pass (docs/loop/README.md).
# The host is reached over SSH, the VM through its libvirt keyboard and a folder the two share. Its user must be signed in
# with the screen unlocked, and leave keyboard and mouse alone for the twelve minutes or so that this takes.
# Nothing is typed there before its screen has been still for ten minutes: somebody may be working in it.
# With --large also: a file of 2 GiB edited with 512 MiB of memory (MKD-50); two or three minutes more, 11 GB of its disk meanwhile.
set -uo pipefail
cd "$(dirname "$0")/.."
HOST=${MARKDOW_VM_HOST:-D}              # SSH alias of the VM's host
DOMAIN=${MARKDOW_VM_DOMAIN:-Win11}
SHARE=${MARKDOW_VM_SHARE:-vm/share}     # the shared folder there, from the login folder
DRIVE=${MARKDOW_VM_DRIVE:-z:}           # the same folder in Windows
QUIET=${MARKDOW_VM_QUIET:-10}           # minutes without a change on its screen before anything is typed
OUT=build-win/vm
large=
case $# in 0) ;; 1) [[ $1 == --large ]] || { echo "usage: $0 [--large]"; exit 2; }; large=1 ;; *) echo "usage: $0 [--large]"; exit 2 ;; esac
[[ $QUIET =~ ^[0-9]{1,2}$ ]] && QUIET=$((10#$QUIET)) && ((QUIET <= 50)) || { echo "MARKDOW_VM_QUIET is a number of minutes from 0 to 50"; exit 2; }
fail() { echo "FAIL: $*"; exit 1; }
not_run() { echo "NOT RUN: $*"; exit 2; }
on_host() { timeout "${T:-30}" ssh -o BatchMode=yes -o ConnectTimeout=10 "$HOST" "$@"; }
box=$SHARE/markdow-gate

[[ $(on_host "virsh -c qemu:///system domstate $DOMAIN" 2>/dev/null | head -n1) == running ]] || not_run "$DOMAIN on $HOST is not reachable or not running"
work=$(mktemp -d)
mine=
waiting=
trap '[[ -z $waiting ]] || kill $waiting 2>/dev/null; rm -rf "$work"; [[ -z $mine ]] || on_host "rm -r $box"' EXIT
picture() { on_host "f=\$(mktemp) && virsh -c qemu:///system screenshot $DOMAIN \$f >/dev/null && gzip -1 -c \$f; rm -f \$f" | gunzip > "$1"; }
still() {  # whether two pictures are the same, but for the taskbar with its clock, what blinks, and a narrow column as of "5 minutes ago"
  python3 - "$1" "$2" 2>/dev/null <<'PY'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(p).convert("L") for p in sys.argv[1:])
if a.size != b.size: sys.exit(1)
changed = ImageChops.difference(a, b).crop((0, 0, a.width, a.height - 60)).point(lambda v: 255 * (v > 24))
count, box = changed.histogram()[255], changed.getbbox()
sys.exit(count > 60 and (count > 400 or box[2] - box[0] > 24))
PY
}
quiet() {  # waits for that; no picture is shown or kept, and one that cannot be had counts as a change
  local n=0 end=$((SECONDS + 3600))
  picture "$work/last"
  while ((n < 2 * QUIET)); do
    ((SECONDS < end)) || return 1
    sleep 30
    picture "$work/now"
    if still "$work/last" "$work/now"; then n=$((n + 1)); else n=0; fi
    mv "$work/now" "$work/last"
  done
}
quiet 2>/dev/null & waiting=$!
scripts/build-windows.sh >/dev/null || fail "cross build"
scripts/build.sh >/dev/null || fail "host build"

mkdir -p "$work/bin" "$work/fx"
cp build-win/markdow{,-unit,-replace-allocation,-source-runs-allocation,-starts}.exe ${large:+build-win/markdow-large.exe} "$work/bin/" || fail "a program is missing"
bash scripts/gui-fixtures.sh "$work/fx" || fail "fixtures"
while read -r rule; do  # a rule that no longer finds its line would hide a changed check
  [[ $(sed -n "$rule;t hit;b;:hit;p" scripts/gui-selftest.txt | wc -l) -gt 0 ]] || fail "gui-selftest-windows.sed: nothing matches $rule"
done < <(grep '^s/' scripts/gui-selftest-windows.sed)
sed -f scripts/gui-selftest-windows.sed scripts/gui-selftest.txt > "$work/fx/script.txt"
python3 - "$work" <<'PY' || fail "packing"  # file names outside ASCII are marked as UTF-8, unlike in tar
import pathlib, sys, zipfile
root = pathlib.Path(sys.argv[1])
with zipfile.ZipFile(root / "gate.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=1) as z:
    for d in ("bin", "fx"):
        for p in sorted((root / d).rglob("*")):
            if p.relative_to(root).parts[:2] != ("fx", "gen"): z.write(p, p.relative_to(root))
PY

wait $waiting; busy=$?
waiting=
[[ $busy == 0 ]] || not_run "somebody seems to be using $DOMAIN: within an hour its screen was not still for $QUIET minutes, or could not be seen"
on_host "mkdir $box" || not_run "$box exists on $HOST: another run is using the VM, or one was cut off (then remove it)"
mine=1
on_host "mkdir $box/out" && T=300 on_host "cat > $box/gate.zip" < "$work/gate.zip" && on_host "cat > $box/gate.ps1" < scripts/windows-vm-gate.ps1 || not_run "copying to $HOST"

keys() {  # each argument is one key combination, "sleep" or text to type
  local c="" a i ch
  for a in "$@"; do
    case $a in
      sleep) c+="sleep 1;" ;;
      text:*) for ((i = 5; i < ${#a}; ++i)); do
          ch=${a:i:1}
          case $ch in
            ' ') ch=KEY_SPACE ;; '\') ch=KEY_BACKSLASH ;; '.') ch=KEY_DOT ;; '-') ch=KEY_MINUS ;; ':') ch="KEY_LEFTSHIFT KEY_SEMICOLON" ;;
            *) ch=KEY_${ch^^} ;;
          esac
          c+="k $ch;"
        done ;;
      *) c+="k $a;" ;;
    esac
  done
  T=60 on_host "k() { virsh -c qemu:///system send-key $DOMAIN --codeset linux --holdtime 40 \$* >/dev/null; sleep 0.04; }; $c"
}
run_box() {  # whether the Run box came up between two pictures: text must never go to a lock screen or another window
  python3 - "$work/before" "$work/after" <<'PY'
import sys
from PIL import Image, ImageChops
a, b = (Image.open(p).convert("L") for p in sys.argv[1:])
if a.size != b.size: sys.exit("the screen changed its size")
w, h = a.size
changed = ImageChops.difference(a, b).point(lambda v: 255 * (v > 24)).crop((0, 0, w, h - 60))  # without the taskbar
count = lambda im: im.histogram()[255]
box = count(changed.crop((0, h // 2, 450, h - 60)))  # it opens there; a lock screen changes as a whole, or not at all
rest = count(changed) - box
print(f"Run box: {box} px changed there, {rest} elsewhere")
sys.exit(not (box > 25000 and rest < 0.08 * w * h))
PY
}
if ((QUIET)); then  # building and copying may have taken longer than the wait
  picture "$work/now"
  still "$work/last" "$work/now" || not_run "somebody came back to $DOMAIN before anything was typed"
fi
started=
for shift in "" KEY_LEFTSHIFT; do  # an input method in Chinese mode takes the letters; Shift is its way out
  picture "$work/before"; keys "KEY_LEFTMETA KEY_R" sleep; picture "$work/after"
  run_box || { keys KEY_ESC; not_run "the Run box did not come up: is the screen locked, or something moving on it?"; }
  keys $shift "KEY_LEFTCTRL KEY_A" "text:powershell -ep bypass -f $DRIVE\\markdow-gate\\gate.ps1" KEY_ENTER
  T=25 on_host "for i in \$(seq 40); do grep -q started $box/out/result.txt 2>/dev/null && exit 0; sleep 0.5; done; exit 1" && started=1 && break
  keys KEY_ESC
done
[[ -n $started ]] || not_run "Windows did not start the script: is a user signed in, the screen unlocked, $DRIVE connected?"
T=$((1200 + 600 * ${large:-0})) on_host "for i in \$(seq $((2200 + 1200 * ${large:-0}))); do grep -q '^finished' $box/out/result.txt && exit 0; sleep 0.5; done; exit 1" || { mine=; fail "no end after $((18 + 10 * ${large:-0})) minutes; $box is left on $HOST"; }

rm -rf "$OUT" && mkdir -p "$OUT"
T=120 on_host "tar -C $box/out -cf - ." | tar -xmf - -C "$OUT" || fail "results"
tr -d '\r' < "$OUT/result.txt" | sed 's/^/windows: /'
bad=0
unit=$(tr -d '\r' < "$OUT/markdow-unit.log" | grep -E '^[0-9]+ tests, [0-9]+ failed$' | tail -n1)
tr -d '\r' < "$OUT/markdow-unit.log" | grep -E '^\[FAIL\]| failed$' | grep -v '^[0-9]* tests' && bad=1
echo "unit: ${unit:-no summary}"
[[ "$unit" =~ ^[1-9][0-9]*\ tests,\ 0\ failed$ ]] || bad=1
tr -d '\r' < "$OUT/gui.log" | grep '^FAIL' | cut -c1-240 && bad=1
gui=$(tr -d '\r' < "$OUT/gui.log" | tail -n1)
echo "gui: ${gui:-no log}, $(ls "$OUT/shots" | wc -l) screenshots in $OUT/shots"
[[ "$gui" == PASS:* ]] || bad=1
for exe in markdow-unit markdow-replace-allocation markdow-source-runs-allocation markdow; do
  grep -q "^rc $exe 0" "$OUT/result.txt" || { echo "$exe did not end with 0"; tail -n 3 "$OUT/$exe.log.err" 2>/dev/null; bad=1; }
done
[[ $(grep -c '^bytes .* same' "$OUT/result.txt") == 2 ]] || { echo "a saved file has other bytes than expected"; bad=1; }
[[ $(ls "$OUT/shots" | wc -l) == $(grep -c '^shot ' scripts/gui-selftest.txt) ]] || { echo "screenshots are missing"; bad=1; }
dark=$(tr -d '\r' < "$OUT/result.txt" | sed -n 's/^dark start rc 0, first 0, brightest \([0-9]*\), pictures [0-9]*, of the window \([0-9]*\)$/\1 \2/p')
read -r brightest window <<< "${dark:-255 0}"
[[ $window -gt 5 && $brightest -le 60 ]] || { echo "the start with the dark theme was light, or not seen from its beginning"; bad=1; }
tr -d '\r' < "$OUT/markdow-starts.log" | grep -v '^ok ' | sed 's/^/starts: /'
unused=$(tr -d '\r' < "$OUT/markdow-starts.log" | sed -n 's/^NOT RUN: //p')
[[ -n $unused ]] || { grep -q '^rc markdow-starts 0' "$OUT/result.txt" && grep -q '^PASS: ' "$OUT/markdow-starts.log"; } || { echo "the checks with several processes failed"; bad=1; }
if [[ -n $large ]]; then
  tr -d '\r' < "$OUT/markdow-large.log" | sed 's/^/large: /'
  grep -q '^rc markdow-large 0' "$OUT/result.txt" && grep -q '^PASS: ' "$OUT/markdow-large.log" || { echo "the large file failed"; bad=1; }
fi
grep -q '^clean' "$OUT/result.txt" || { echo "files are left in the VM"; bad=1; }
python3 - "$OUT/shots/line-spacing.png" <<'PY' || { echo "the selection has gaps between spaced rows"; bad=1; }  # everything is selected
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB")
rows = [any(im.getpixel((x, y)) == (0xAD, 0xD1, 0xFF) for x in range(im.width)) for y in range(im.height)]
first, last = rows.index(True), len(rows) - 1 - rows[::-1].index(True)
gap = max(map(len, "".join(" x"[r] for r in rows[first:last + 1]).split("x")))
print(f"selection from {first} to {last}, at most {gap} px without it")
sys.exit(last - first < 100 or gap > 1)  # one where two rows meet inside a pixel, or a stroke covers it
PY
dirty=$(git status --porcelain -- src tests scripts benchmarks cmake CMakeLists.txt)
echo "program: $(strings -a build-win/markdow.exe | grep -m1 '^commit=')${dirty:+ with changes that are not committed}"
[[ $bad == 0 ]] || fail "see $OUT"
[[ -z $unused ]] || not_run "the checks with several processes: $unused"
echo "PASS: native Windows gate${large:+, with the large file}"
