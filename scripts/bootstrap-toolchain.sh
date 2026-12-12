#!/usr/bin/env bash
# Unpacks the Windows cross toolchain into $MARKDOW_TOOLCHAIN without root (spec MKD-47 W1):
# MinGW-w64 GCC 13 (posix threads), Wine 9 (smoke tests only, ADR-0001), NSIS (installer, MD-019),
# Xvfb and Wine fonts (GUI smoke, MKD-52).
# Ubuntu 24.04 packages are fetched with `apt-get download` and extracted with `dpkg-deb -x`.
# Re-running reuses downloaded packages. Writes $MARKDOW_TOOLCHAIN/packages.txt (name, version).
set -euo pipefail
TC=${MARKDOW_TOOLCHAIN:-$HOME/.local/opt/markdow-toolchain}
PKGS=(g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix-runtime
  gcc-mingw-w64-base binutils-mingw-w64-x86-64 mingw-w64-x86-64-dev mingw-w64-common
  wine64 libwine wine libcapi20-3t64 ocl-icd-libopencl1 libz-mingw-w64
  nsis nsis-common
  xvfb fonts-wine)  # GUI smoke under Xvfb (spec MKD-52); xvfb uses the host X libraries
mkdir -p "$TC/debs" "$TC/root"
cd "$TC/debs"
missing=()
for p in "${PKGS[@]}"; do compgen -G "${p}_*.deb" >/dev/null || missing+=("$p"); done
((${#missing[@]} == 0)) || apt-get download "${missing[@]}"
: > "$TC/packages.txt"
for p in "${PKGS[@]}"; do
  deb=$(ls "${p}"_*.deb | head -n1)
  dpkg-deb -x "$deb" "$TC/root"
  printf '%s %s\n' "$(dpkg-deb -f "$deb" Package)" "$(dpkg-deb -f "$deb" Version)" >> "$TC/packages.txt"
done
# Debian's wineserver wrapper hard-codes /usr/lib/wine; point it at the unpacked binary instead.
if [[ ! -L "$TC/root/usr/lib/wine/wineserver" ]]; then
  rm -f "$TC/root/usr/lib/wine/wineserver"
  ln -s wineserver64 "$TC/root/usr/lib/wine/wineserver"
fi
echo "toolchain ready in $TC"
