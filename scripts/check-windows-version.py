#!/usr/bin/env python3
"""Check the fixed FileVersion and ProductVersion of our Windows beta binaries."""

from pathlib import Path
import struct
import sys


def check(path: Path, version: str) -> None:
    image = path.read_bytes()
    # Both windres and NSIS emit a single VS_VERSION_INFO with a DWORD-aligned fixed value.
    key = "VS_VERSION_INFO\0".encode("utf-16le")
    at = image.find(key)
    offset = (at + len(key) + 3) & ~3
    if at < 6 or offset + 52 > len(image) or image.count(key) != 1:
        raise SystemExit(f"FAIL: {path} has no unambiguous version resource")
    signature, _, file_hi, file_lo, product_hi, product_lo = struct.unpack_from("<6I", image, offset)
    if signature != 0xFEEF04BD:
        raise SystemExit(f"FAIL: {path} has invalid VS_FIXEDFILEINFO")
    for field, hi, lo in (("FileVersion", file_hi, file_lo), ("ProductVersion", product_hi, product_lo)):
        actual = f"{hi >> 16}.{hi & 65535}.{lo >> 16}.{lo & 65535}"
        if actual != version + ".0":
            raise SystemExit(f"FAIL: {path} {field}={actual}, expected {version}.0")
    print(f"PASS: {path} FileVersion and ProductVersion {version}.0")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit("usage: check-windows-version.py VERSION BINARY...")
    for filename in sys.argv[2:]:
        check(Path(filename), sys.argv[1])
