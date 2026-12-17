#!/usr/bin/env python3
"""Build the transparent Rajdhani glyph bitmaps used by the bezel text.

The watch rotates these at draw time with graphics_draw_rotated_bitmap(), so
they are kept as anti-aliased 8-bit bitmaps.  The hatch glyph is cropped from
Infocal's original hatch sheet.

Run with the Pebble SDK Python (it provides freetype-py), for example:

  "/Users/.../Pebble SDK/SDKs/4.44/.venv/bin/python" tools/gen_bitmap_fonts.py
"""

import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'resources', 'fonts', 'source')
TTF = os.path.join(ROOT, 'resources', 'fonts', 'source',
                   'Rajdhani-SemiBold.ttf')
IMG_DIR = os.path.join(ROOT, 'resources', 'images')
HEADER = os.path.join(ROOT, 'src', 'c', 'bezel_font_data.h')

CHARS = ' 0123456789%-.:ABCDEFGHIJKLMNOPRSTUVWYZ'
DEGREE = 0xB0
PIXEL_HEIGHT = 20


def read_png_gray(path):
    data = open(path, 'rb').read()
    pos = 8
    idat = b''
    width = height = None
    while pos < len(data):
        length = struct.unpack('>I', data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, bit_depth, color_type, comp, filt, inter = \
                struct.unpack('>IIBBBBB', chunk)
        elif kind == b'IDAT':
            idat += chunk
        elif kind == b'IEND':
            break
    raw = zlib.decompress(idat)
    stride = width
    out = bytearray()
    prev = bytearray(stride)
    p = 0
    for _ in range(height):
        f = raw[p]
        p += 1
        row = bytearray(raw[p:p + stride])
        p += stride
        if f == 1:
            for i in range(1, stride):
                row[i] = (row[i] + row[i - 1]) & 255
        elif f == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                a = row[i - 1] if i else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a = row[i - 1] if i else 0
                b = prev[i]
                c = prev[i - 1] if i else 0
                pp = a + b - c
                pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 255
        out += row
        prev = row
    return width, height, out


def write_rgba_png(path, width, height, rgba):
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff))
    ihdr = struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw += rgba[y * width * 4:(y + 1) * width * 4]
    blob = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr) +
            chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))
    open(path, 'wb').write(blob)


def write_indexed_png(path, width, height, indices):
    """4-bit indexed PNG with 16 white levels and matching alpha in tRNS."""
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff))
    ihdr = struct.pack('>IIBBBBB', width, height, 4, 3, 0, 0, 0)
    plte = b'\xff\xff\xff' * 16
    trns = bytes(min(255, i * 17) for i in range(16))
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        row = indices[y * width:(y + 1) * width]
        for i in range(0, width, 2):
            hi = row[i] & 0x0f
            lo = row[i + 1] & 0x0f if i + 1 < width else 0
            raw.append((hi << 4) | lo)
    blob = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr) +
            chunk(b'PLTE', plte) + chunk(b'tRNS', trns) +
            chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))
    open(path, 'wb').write(blob)


def main():
    import freetype

    os.makedirs(IMG_DIR, exist_ok=True)
    os.makedirs(os.path.dirname(HEADER), exist_ok=True)

    face = freetype.Face(TTF)
    face.set_pixel_sizes(0, PIXEL_HEIGHT)
    glyphs = []
    for ch in CHARS:
        if ch == ' ':
            continue
        codepoint = ord(ch)
        face.load_char(ch, freetype.FT_LOAD_RENDER)
        bmp = face.glyph.bitmap
        w, h = bmp.width, bmp.rows
        if not w or not h:
            continue
        indices = bytearray(w * h)
        pitch = bmp.pitch
        for y in range(h):
            for x in range(w):
                a = bmp.buffer[y * pitch + x]
                indices[y * w + x] = min(15, (a + 8) // 17)
        write_indexed_png(os.path.join(IMG_DIR, 'bz_%d.png' % codepoint),
                          w, h, indices)
        glyphs.append((codepoint, w, h))

    # Degree glyph: the watch strings use ^ as a compact placeholder.
    face.load_char('\u00b0', freetype.FT_LOAD_RENDER)
    bmp = face.glyph.bitmap
    w, h = bmp.width, bmp.rows
    if w and h:
        indices = bytearray(w * h)
        for y in range(h):
            for x in range(w):
                a = bmp.buffer[y * bmp.pitch + x]
                indices[y * w + x] = min(15, (a + 8) // 17)
        write_indexed_png(os.path.join(IMG_DIR, 'bz_176.png'), w, h, indices)
        glyphs.append((DEGREE, w, h))

    out = ['// Generated by tools/gen_bitmap_fonts.py -- do not edit.',
           '#pragma once',
           '#include <pebble.h>',
           '',
           'typedef struct {',
           '  uint8_t code;',
           '  uint8_t w, h;',
           '  uint32_t resource;',
           '} BezelGlyph;',
           '',
           'static const BezelGlyph s_bezel_glyphs[] = {']
    for codepoint, w, h in sorted(glyphs):
        out.append('  {%d, %d, %d, RESOURCE_ID_BZ_C%d},' %
                   (codepoint, w, h, codepoint))
    out.append('};')
    out.append('#define BEZEL_GLYPH_COUNT (sizeof(s_bezel_glyphs) / '
               'sizeof(s_bezel_glyphs[0]))')
    out.append('')
    open(HEADER, 'w').write('\n'.join(out))

    # Hatch: crop x=1 y=151 w=103 h=74 from the original hatch sheet.
    w, h, gray = read_png_gray(os.path.join(SRC, 'hatch-source.png'))
    hx, hy, hw, hh = 1, 151, 103, 74
    rgba = bytearray(hw * hh * 4)
    for y in range(hh):
        for x in range(hw):
            v = gray[(hy + y) * w + (hx + x)]
            idx = (y * hw + x) * 4
            rgba[idx + 3] = 255 if v > 100 else 0
    write_rgba_png(os.path.join(IMG_DIR, 'hatch.png'), hw, hh, rgba)

    print('wrote %d Rajdhani glyphs at %dpx' % (len(glyphs), PIXEL_HEIGHT))


if __name__ == '__main__':
    main()
