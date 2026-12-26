#!/usr/bin/env bash
# gui-fixtures.sh DIR: the files scripts/gui-selftest.txt works on, for Wine (test-gui.sh) and Windows (test-windows-vm.sh).
# Needs build/markdow-bench.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$1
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
