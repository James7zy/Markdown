#!/usr/bin/env bash
# Builds the Windows beta packages (spec MKD-46 P6, ADR-0005 §8) into dist/:
#   markdow-<version>-setup.exe     per-user NSIS installer (no administrator rights)
#   markdow-<version>-portable.zip  markdow/markdow.exe + markdow/内测说明.txt
# Then checks the installer under Wine in a fresh prefix: silent install, files and registry, the installed
# program edits and saves a file (--self-test under Xvfb), silent uninstall leaves no files or registry entries.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/windows-env.sh
TC=${MARKDOW_TOOLCHAIN:-$HOME/.local/opt/markdow-toolchain}
fail() { echo "FAIL: $*" >&2; exit 1; }
MAKENSIS=$(command -v makensis || echo "$TC/root/usr/bin/makensis")
[[ -x "$MAKENSIS" ]] || fail "makensis missing; run scripts/bootstrap-toolchain.sh"
if [[ "$MAKENSIS" == "$TC"/* ]]; then
  export NSISDIR=$TC/root/usr/share/nsis
  export LD_LIBRARY_PATH=$TC/root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
fi
XVFB=$TC/root/usr/bin/Xvfb
[[ -x "$XVFB" ]] || fail "Xvfb missing; run scripts/bootstrap-toolchain.sh"

VERSION=$(sed -n 's/^project(markdow VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[[ -n "$VERSION" ]] || fail "no project version in CMakeLists.txt"
# A delivered version stays byte-for-byte: testers check it against its SHA-256 list and roll back to it.
for f in setup.exe portable.zip SHA256SUMS.txt; do
  if [[ -e dist/markdow-$VERSION-$f && "${MARKDOW_REPACK:-}" != 1 ]]; then
    fail "dist already holds markdow-$VERSION-$f; raise the version in CMakeLists.txt (MARKDOW_REPACK=1 rebuilds it)"
  fi
done
# About and crash records name the commit, so the package must be built from exactly that commit.
inputs=(src packaging scripts cmake CMakeLists.txt)
git diff --quiet HEAD -- "${inputs[@]}" || fail "uncommitted changes in the build inputs; commit them first"
[[ -z "$(git ls-files --others --exclude-standard -- "${inputs[@]}")" ]] || fail "untracked files in the build inputs"
scripts/build-windows.sh >/dev/null
commit=$(git rev-parse --short HEAD)
grep -q "MARKDOW_COMMIT_STR \"$commit\"" build-win/generated/app/win32/version.h || fail "the build is not stamped $commit"
stage=build-win/stage
out=build-win/release  # moved into dist/ only after every check passed
rm -rf "$stage" "$out" && mkdir -p "$stage" "$out"
cp build-win/markdow.exe packaging/windows/内测说明.txt src/app/win32/markdow.ico "$stage/"
setup=$out/markdow-$VERSION-setup.exe
portable=$out/markdow-$VERSION-portable.zip
"$MAKENSIS" -V2 -DVERSION="$VERSION" -DSRCDIR="$(realpath "$stage")" -DOUTFILE="$(realpath -m "$setup")" \
  packaging/windows/installer.nsi >/dev/null || fail "makensis failed"
python3 scripts/check-windows-version.py "$VERSION" "$stage/markdow.exe" "$setup"
rm -f "$portable"
python3 - "$portable" "$stage/markdow.exe" "$stage/内测说明.txt" <<'PY'
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    for f in sys.argv[2:]:
        z.write(f, "markdow/" + os.path.basename(f))
PY

# Smoke test in a fresh prefix, so "nothing left behind" is checked against a clean registry.
export WINEPREFIX=$(realpath -m build-win/wineprefix-pkg)
export WINEDEBUG=-all
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"  # no menu entries on the Linux host
WINESERVER=$(dirname "$WINE")/wineserver
[[ -x "$WINESERVER" ]] || WINESERVER=$(command -v wineserver || echo "$TC/root/usr/lib/wine/wineserver")
work=$(mktemp -d "${TMPDIR:-/tmp}/markdow-pkg.XXXXXX")
XPID=
cleanup() {
  [[ -n "$XPID" ]] && kill "$XPID" 2>/dev/null
  "$WINESERVER" -k 2>/dev/null
  rm -rf "$work"
  return 0
}
trap cleanup EXIT
rm -rf "$WINEPREFIX"
"$WINE" wineboot -i >/dev/null 2>&1 || true
cp -f "$TC/root/usr/x86_64-w64-mingw32/lib/zlib1.dll" "$WINEPREFIX/drive_c/windows/system32/"
DISPLAY_NUM=${PKG_DISPLAY:-96}
"$XVFB" ":$DISPLAY_NUM" -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 &
XPID=$!
sleep 1
kill -0 $XPID 2>/dev/null || fail "Xvfb could not start on :$DISPLAY_NUM (set PKG_DISPLAY to a free display)"
export DISPLAY=:$DISPLAY_NUM
reg_has() { "$WINE" reg query "$1" ${2:+/v "$2"} >/dev/null 2>&1; }
reg_default() { "$WINE" reg query "$1" /ve 2>/dev/null | tr -d '\r' | grep -v '(value not set)' | sed -n 's/.*REG_SZ[[:space:]]*//p'; }
winpath() { "$WINE" winepath -w "$1" 2>/dev/null | tr -d '\r'; }
UNINST='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\markdow'

# Another program's association exists before we install; install and uninstall must keep it (P3, P4).
"$WINE" reg add 'HKCU\Software\Classes\.md' /ve /t REG_SZ /d other.md /f >/dev/null 2>&1 || fail "cannot seed registry"
"$WINE" reg add 'HKCU\Software\Classes\.md\OpenWithProgids' /v other.md /t REG_SZ /d "" /f >/dev/null 2>&1 ||
  fail "cannot seed registry"

"$WINE" "$setup" /S >/dev/null 2>&1 || fail "silent install failed"
user_dir=$(ls -d "$WINEPREFIX"/drive_c/users/*/ | grep -v '/Public/$' | head -n1 || true)
[[ -n "$user_dir" ]] || fail "no user profile in the Wine prefix"
inst="${user_dir}AppData/Local/Programs/markdow"
for f in markdow.exe uninstall.exe 内测说明.txt; do [[ -f "$inst/$f" ]] || fail "installed file missing: $f"; done
cmp -s "$inst/markdow.exe" build-win/markdow.exe || fail "installed markdow.exe differs from the build"
"$WINE" reg query "$UNINST" /v DisplayVersion 2>/dev/null | tr -d '\r' | grep -q "$VERSION" || fail "uninstall entry missing"
for v in UninstallString QuietUninstallString InstallLocation EstimatedSize; do reg_has "$UNINST" $v || fail "uninstall entry lacks $v"; done
reg_has 'HKCU\Software\Classes\markdow.md\shell\open\command' || fail "ProgID missing"
reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' markdow.md || fail ".md Open with entry missing"
reg_has 'HKCU\Software\Classes\.markdown\OpenWithProgids' markdow.md || fail ".markdown Open with entry missing"
[[ "$(reg_default 'HKCU\Software\Classes\.md')" == other.md ]] || fail "installer changed the default program for .md"
[[ -z "$(reg_default 'HKCU\Software\Classes\.markdown')" ]] || fail "installer set a default program for .markdown"
[[ -n "$(find "${user_dir}" -path '*Start Menu/Programs/markdow.lnk' -print -quit)" ]] || fail "Start menu shortcut missing"

# Read back only the two expected files from the actual ZIP before exercising it.
python3 - "$VERSION" "$portable" "$stage" "$work" <<'PY'
from pathlib import Path
import sys, zipfile
version, archive, stage, work = sys.argv[1:]
names = ["markdow/markdow.exe", "markdow/内测说明.txt"]
with zipfile.ZipFile(archive) as z:
    if sorted(z.namelist()) != names:
        sys.exit("FAIL: unexpected portable ZIP entries")
    for name in names:
        if z.read(name) != (Path(stage) / Path(name).name).read_bytes():
            sys.exit(f"FAIL: portable contents differ for {name}")
    notes = z.read(names[1])
    if not notes.startswith(f"\ufeffmarkdow {version} 内测".encode()) or b"\n" in notes.replace(b"\r\n", b""):
        sys.exit("FAIL: portable instructions version, BOM or line endings")
    for term in ("Ctrl+H ", "后台", "Esc", "一次撤销", "手动保存", "回退", "Ctrl+/", "阅读模式（只读）", "本地 PNG",
                 "先确认", "同一目录", "8 MiB", "远程图片", "按 Alt 或 F10", "右键", "Ctrl+Shift+O",
                 "大纲", "深色", "再安装保留的 0.1.8",
                 "行号", "Ctrl+Shift+K", "Shift+Enter", "assets", "一次最多 20 个", "恢复默认设置", "HKCU\\Software\\markdow",
                 "一个文件只开一个窗口", "一次最多 20 份", "清除位置记录", "文档统计", "0.1.9 修复"):
        if term.encode() not in notes:
            sys.exit(f"FAIL: portable instructions missing {term}")
    z.extractall(work)
PY
cmp "$inst/内测说明.txt" "$stage/内测说明.txt"
echo "PASS: portable ZIP and installed notes match staged version $VERSION"

# The installed program runs: new document, Chinese text, Save As, byte-exact check.
wdir=$(winpath "$work" | tr '\\' '/')
: > "$work/log.txt"  # the self-test appends to an existing log
cat >"$work/script.txt" <<CASE
new
type 安装猫🙂\n第二行猫🙂
replace-all 猫🙂|海🌊
expect-message 已替换 2 处
expect-text 安装海🌊\n第二行海🌊
cmd undo
expect-text 安装猫🙂\n第二行猫🙂
expect-dirty 1
cmd redo
saveas $wdir/try.md
expect-dirty 0
new
open $wdir/try.md
expect-text 安装海🌊\n第二行海🌊
quit
CASE
rc=0
timeout 60s "$WINE" "$inst/markdow.exe" --self-test "$(winpath "$work/script.txt")" "$(winpath "$work/log.txt")" >/dev/null 2>&1 || rc=$?
summary=$(tr -d '\r' < "$work/log.txt" | tail -n1)
[[ $rc -eq 0 && "$summary" == PASS:* ]] || {
  tr -d '\r' < "$work/log.txt" | grep -v '^ok ' >&2 || true
  fail "installed program self-test rc=$rc: $summary"
}
printf '安装海🌊\n第二行海🌊' | cmp - "$work/try.md" || fail "installed program saved wrong bytes"
echo "PASS: installed Unicode replace, undo, redo, save and reopen ($summary)"

for exe in "$inst/markdow.exe" "$work/markdow/markdow.exe"; do
  EXE="$exe" bash scripts/check-gui-markdown.sh
  EXE="$exe" bash scripts/check-gui-reading.sh
  EXE="$exe" bash scripts/check-gui-compact.sh
  EXE="$exe" bash scripts/check-gui-writing.sh
done

# The same program in both packages (compared above): each of the longer checks once, some here and some there.
"$WINE" build-win/markdow-starts.exe "$(winpath "$inst/markdow.exe")" 'C:\' || fail "starts next to other windows"
EXE="$inst/markdow.exe" bash scripts/check-gui-places.sh
EXE="$work/markdow/markdow.exe" bash scripts/check-gui-stats.sh

EXE="$inst/markdow.exe" bash scripts/check-gui-crash.sh "$work" "$wdir"
EXE="$work/markdow/markdow.exe" bash scripts/check-gui-recovery.sh "$work" "$wdir"

# While markdow runs, a silent uninstall or reinstall refuses (exit code 3) and changes nothing (gate-2 M1).
: > "$work/run.txt"
printf 'new\npause 30000\nquit\n' > "$work/hold.txt"
"$WINE" "$inst/markdow.exe" --self-test "$(winpath "$work/hold.txt")" "$(winpath "$work/run.txt")" >/dev/null 2>&1 &
APP=$!
for _ in $(seq 100); do grep -q '^ok   new' "$work/run.txt" 2>/dev/null && break; sleep 0.3; done
grep -q '^ok   new' "$work/run.txt" || fail "installed program did not start"
rc=0
"$WINE" "$inst/uninstall.exe" /S _?="$(winpath "$inst")" >/dev/null 2>&1 || rc=$?
[[ $rc -eq 3 ]] || fail "uninstall while markdow runs exited $rc, expected 3"
rc=0
"$WINE" "$setup" /S >/dev/null 2>&1 || rc=$?
[[ $rc -eq 3 ]] || fail "install while markdow runs exited $rc, expected 3"
[[ -f "$inst/markdow.exe" && -f "$inst/uninstall.exe" ]] || fail "refused uninstall removed files"
reg_has "$UNINST" || fail "refused uninstall removed the uninstall entry"
wait $APP || true

# Uninstall exactly as Settings > Apps does it: QuietUninstallString (copies itself to %TEMP% and returns).
quiet=$("$WINE" reg query "$UNINST" /v QuietUninstallString 2>/dev/null | tr -d '\r' | sed -n 's/.*REG_SZ[[:space:]]*//p')
[[ "$quiet" == '"'*'uninstall.exe" /S' ]] || fail "unexpected QuietUninstallString: $quiet"
quiet_exe=${quiet%\" /S}
"$WINE" "${quiet_exe#\"}" /S >/dev/null 2>&1 || fail "silent uninstall failed"
for _ in $(seq 100); do [[ -e "$inst" ]] || break; sleep 0.3; done
[[ ! -e "$inst" ]] || fail "uninstall left $(ls "$inst" | tr '\n' ' ')"
[[ -z "$(find "${user_dir}" -path '*Start Menu/Programs/markdow.lnk' -print -quit)" ]] || fail "uninstall left the shortcut"
for key in "$UNINST" 'HKCU\Software\markdow' 'HKCU\Software\Classes\markdow.md' 'HKCU\Software\Classes\Applications\markdow.exe'; do
  if reg_has "$key"; then fail "uninstall left $key"; fi
done
if reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' markdow.md; then fail "uninstall left the .md Open with entry"; fi
if reg_has 'HKCU\Software\Classes\.markdown'; then fail "uninstall left the .markdown key"; fi
reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' other.md || fail "uninstall removed another program's .md entry"
[[ "$(reg_default 'HKCU\Software\Classes\.md')" == other.md ]] || fail "uninstall changed the default program for .md"

(cd "$out" && sha256sum "markdow-$VERSION-portable.zip" "markdow-$VERSION-setup.exe" >"markdow-$VERSION-SHA256SUMS.txt")
mkdir -p dist
mv -f "$out"/markdow-"$VERSION"-* dist/
setup=dist/markdow-$VERSION-setup.exe
portable=dist/markdow-$VERSION-portable.zip
ls -l "$setup" "$portable" | awk '{print $5, $9}'
echo "PASS: Windows packages built and install/uninstall checked under Wine"
