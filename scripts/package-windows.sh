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

scripts/build-windows.sh >/dev/null
VERSION=$(sed -n 's/^project(markdow VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[[ -n "$VERSION" ]] || fail "no project version in CMakeLists.txt"
stage=build-win/stage
rm -rf "$stage" && mkdir -p "$stage" dist
cp build-win/markdow.exe packaging/windows/内测说明.txt packaging/windows/markdow.ico "$stage/"
setup=dist/markdow-$VERSION-setup.exe
portable=dist/markdow-$VERSION-portable.zip
"$MAKENSIS" -V2 -DVERSION="$VERSION" -DSRCDIR="$(realpath "$stage")" -DOUTFILE="$(realpath -m "$setup")" \
  packaging/windows/installer.nsi >/dev/null || fail "makensis failed"
rm -f "$portable"
python3 - "$portable" "$stage/markdow.exe" "$stage/内测说明.txt" <<'PY'
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    for f in sys.argv[2:]:
        z.write(f, "markdow/" + os.path.basename(f))
PY

# Smoke test in a fresh prefix, so "nothing left behind" is checked against a clean registry.
export WINEPREFIX=$(realpath -m build-win/wineprefix-pkg)
rm -rf "$WINEPREFIX"
export WINEDEBUG=-all
"$WINE" wineboot -i >/dev/null 2>&1 || true
cp -f "$TC/root/usr/x86_64-w64-mingw32/lib/zlib1.dll" "$WINEPREFIX/drive_c/windows/system32/"
DISPLAY_NUM=${PKG_DISPLAY:-96}
"$XVFB" ":$DISPLAY_NUM" -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 &
XPID=$!
sleep 1
kill -0 $XPID 2>/dev/null || fail "Xvfb could not start on :$DISPLAY_NUM (set PKG_DISPLAY to a free display)"
trap 'kill $XPID 2>/dev/null || true; WINEPREFIX=$WINEPREFIX "$TC/root/usr/lib/wine/wineserver" -k 2>/dev/null || true' EXIT
export DISPLAY=:$DISPLAY_NUM
reg_has() { "$WINE" reg query "$1" ${2:+/v "$2"} >/dev/null 2>&1; }
UNINST='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\markdow'

"$WINE" "$setup" /S >/dev/null 2>&1 || fail "silent install failed"
user_dir=$(ls -d "$WINEPREFIX"/drive_c/users/*/ | grep -v '/Public/$' | head -n1)
inst="${user_dir}AppData/Local/Programs/markdow"
for f in markdow.exe uninstall.exe 内测说明.txt; do [[ -f "$inst/$f" ]] || fail "installed file missing: $f"; done
cmp -s "$inst/markdow.exe" build-win/markdow.exe || fail "installed markdow.exe differs from the build"
"$WINE" reg query "$UNINST" /v DisplayVersion 2>/dev/null | tr -d '\r' | grep -q "$VERSION" || fail "uninstall entry missing"
for v in UninstallString QuietUninstallString InstallLocation EstimatedSize; do reg_has "$UNINST" $v || fail "uninstall entry lacks $v"; done
reg_has 'HKCU\Software\Classes\markdow.md\shell\open\command' || fail "ProgID missing"
reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' markdow.md || fail ".md Open with entry missing"
reg_has 'HKCU\Software\Classes\.markdown\OpenWithProgids' markdow.md || fail ".markdown Open with entry missing"
# The default program for .md is the key's default value; the installer must not set it.
"$WINE" reg query 'HKCU\Software\Classes\.md' /ve 2>/dev/null | tr -d '\r' | grep -v '(value not set)' | grep -q 'REG_SZ[[:space:]]*[^[:space:]]' &&
  fail "installer took over the default program for .md"
[[ -n "$(find "${user_dir}" -path '*Start Menu/Programs/markdow.lnk' -print -quit)" ]] || fail "Start menu shortcut missing"

# Another program's association survives our uninstall (P4).
"$WINE" reg add 'HKCU\Software\Classes\.md\OpenWithProgids' /v other.md /t REG_SZ /d "" /f >/dev/null 2>&1

# The installed program runs: new document, Chinese text, Save As, byte-exact check.
work=$(mktemp -d "${TMPDIR:-/tmp}/markdow-pkg.XXXXXX")
wdir=$("$WINE" winepath -w "$work" 2>/dev/null | tr -d '\r' | tr '\\' '/')
: > "$work/log.txt"  # the self-test appends to an existing log
printf 'new\ntype 安装后试用\\n第二行\nsaveas %s/try.md\nexpect-dirty 0\nquit\n' "$wdir" > "$work/script.txt"
"$WINE" "$inst/markdow.exe" --self-test "$("$WINE" winepath -w "$work/script.txt" | tr -d '\r')" \
  "$("$WINE" winepath -w "$work/log.txt" | tr -d '\r')" >/dev/null 2>&1 || true
summary=$(tr -d '\r' < "$work/log.txt" 2>/dev/null | tail -n1)
[[ "$summary" == PASS:* ]] || { tr -d '\r' < "$work/log.txt" 2>/dev/null | grep -v '^ok ' >&2; fail "installed program self-test: $summary"; }
[[ "$(cat "$work/try.md")" == $'安装后试用\n第二行' ]] || fail "installed program saved wrong bytes"
rm -rf "$work"

# _?= runs the uninstaller in place and waits for it; it cannot delete its own file then, so we do.
"$WINE" "$inst/uninstall.exe" /S _?="$("$WINE" winepath -w "$inst" | tr -d '\r')" >/dev/null 2>&1 ||
  fail "silent uninstall failed"
[[ ! -e "$inst/markdow.exe" && ! -e "$inst/内测说明.txt" ]] || fail "uninstall left program files"
rm -f "$inst/uninstall.exe" && rmdir "$inst"
[[ -z "$(find "${user_dir}" -path '*Start Menu/Programs/markdow.lnk' -print -quit)" ]] || fail "uninstall left the shortcut"
for key in "$UNINST" 'HKCU\Software\markdow' 'HKCU\Software\Classes\markdow.md' 'HKCU\Software\Classes\Applications\markdow.exe'; do
  if reg_has "$key"; then fail "uninstall left $key"; fi
done
if reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' markdow.md; then fail "uninstall left the .md Open with entry"; fi
reg_has 'HKCU\Software\Classes\.md\OpenWithProgids' other.md || fail "uninstall removed another program's .md entry"

ls -l "$setup" "$portable" | awk '{print $5, $9}'
echo "PASS: Windows packages built and install/uninstall checked under Wine"
