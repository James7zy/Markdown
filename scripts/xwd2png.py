# Converts a 24/32-bit ZPixmap XWD (from `xwd -root`) to PNG; optional crop "x,y,w,h".
import struct, sys
from PIL import Image
data = open(sys.argv[1], 'rb').read()
h = struct.unpack('>25I', data[:100])
header_size, fmt, depth, width, height = h[0], h[2], h[3], h[4], h[5]
bpp, bpl, ncolors = h[11], h[12], h[19]
off = header_size + ncolors * 12
# Xvfb at depth 24 packs three bytes per pixel (bits_per_pixel 24); reading it as BGRX skews columns and colours.
packed = bpp == 24
img = Image.frombuffer('RGB' if packed else 'RGBX', (width, height), data[off:off + bpl * height], 'raw',
                       'BGR' if packed else 'BGRX', bpl, 1).convert('RGB')
if len(sys.argv) > 3:
    x, y, w, hh = map(int, sys.argv[3].split(','))
    img = img.crop((x, y, x + w, y + hh))
img.save(sys.argv[2])
