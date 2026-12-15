# Source this file: puts the MinGW-w64 cross compilers on PATH and defines WINE (spec MKD-47).
# System-installed tools win; otherwise the unpacked toolchain from scripts/bootstrap-toolchain.sh is used.
MARKDOW_TOOLCHAIN=${MARKDOW_TOOLCHAIN:-$HOME/.local/opt/markdow-toolchain}
if ! command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1; then
  export PATH="$MARKDOW_TOOLCHAIN/root/usr/bin:$PATH"
fi
if command -v wine >/dev/null 2>&1; then
  WINE=$(command -v wine)
else
  WINE="$MARKDOW_TOOLCHAIN/root/usr/lib/wine/wine64"
  export LD_LIBRARY_PATH="$MARKDOW_TOOLCHAIN/root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
  export WINEDLLPATH="$MARKDOW_TOOLCHAIN/root/usr/x86_64-w64-mingw32/lib"
  # Wine's shell32 loads zlib1.dll through the Windows search path, even in console tests.
  export WINEPATH="${WINEPATH:+$WINEPATH;}Z:${WINEDLLPATH//\//\\}"
fi
export WINE
export WINEPREFIX=${WINEPREFIX:-$MARKDOW_TOOLCHAIN/wineprefix}
export WINEDEBUG=${WINEDEBUG:--all}
export WINEDLLOVERRIDES=${WINEDLLOVERRIDES:-mscoree,mshtml=}
