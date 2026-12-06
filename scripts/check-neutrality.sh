#!/usr/bin/env bash
# ADR-0002 / spec A7: L2 code must not include OS or ISA headers or branch on platform macros.
# Usage: scripts/check-neutrality.sh PATH...   (main.cpp files are CLI code and are skipped)
# Exit: 0 clean, 1 violation found (each printed as "FAIL: file:line: text"), 2 usage.
set -uo pipefail
(($# > 0)) || { echo "usage: $0 PATH..." >&2; exit 2; }
ws='[[:space:]]*'
# OS and ISA headers, angle-bracket or quoted, with any spacing after '#'.
include="^${ws}#${ws}include${ws}[<\"]([^>\"]*/)?(windows|winbase|unistd|fcntl|pthread|dlfcn|io|cpuid|[A-Za-z0-9_]*intrin|arm_neon|arm_sve|arm_acle)\.h[>\"]"
sys_include="^${ws}#${ws}include${ws}[<\"](sys|mach|linux|asm)/"
# Conditional compilation on OS or ISA macros.
platform_if="^${ws}#${ws}(if|ifdef|ifndef|elif)\b.*\b(_WIN32|_WIN64|__linux__|__APPLE__|__unix__|__x86_64__|_M_X64|_M_IX86|__i386__|__aarch64__|_M_ARM64|__arm__|__riscv|__SSE[0-9_]*__|__AVX[0-9A-Z_]*__|__ARM_NEON)\b"
hits=$(grep -rnE --exclude=main.cpp -e "$include" -e "$sys_include" -e "$platform_if" "$@")
if [[ -n "$hits" ]]; then
  sed 's/^/FAIL: /' <<<"$hits"
  exit 1
fi
echo "neutrality check: PASS"
