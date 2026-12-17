#!/usr/bin/env python3
"""Build the bezel glyph atlases and hatch bitmap.

Infocal renders its curved bezel labels with a set of fonts, one for every 3
degrees of rotation, so the glyphs are rasterized at the angle they are shown
at instead of rotating a bitmap at draw time.  This script does the same for
the Pebble face: it uses FreeType to render Rajdhani SemiBold glyphs at 3
degree steps from -90 to +90 degrees, anti-aliased and aligned to a common
baseline, and packs each angle into a small 2-bit palette atlas.

Each atlas has four alpha levels, matching what Pebble's 2-bit alpha palette
can display, and is drawn unrotated with graphics_draw_bitmap_in_rect().
The hatch glyph is cropped from Infocal's original hatch sheet.

Run with the Pebble SDK Python (it provides freetype-py), for example:

  "/Users/.../Pebble SDK/SDKs/4.44/.venv/bin/python" tools/gen_bitmap_fonts.py
"""

import math
import os
import struct
import zlib

import freetype

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'resources', 'fonts', 'source')
TTF = os.path.join(ROOT, 'resources', 'fonts', 'source',
                   'Rajdhani-SemiBold.ttf')
IMG_DIR = os.path.join(ROOT, 'resources', 'images')
HEADER = os.path.join(ROOT, 'src', 'c', 'bezel_font_data.h')

CHARS = ' 0123456789%-.:ABCDEFGHIJKLMNOPRSTUVWYZ'
DEGREE = 0xB0
PIXEL_HEIGHT = 20
CAP_MID = 6.5  # height of the middle of the cap height above the baseline

# Infocal's font pages cover the whole readable range in 3 degree steps.
ANGLE_MIN = -90
ANGLE_STEP = 3
ANGLE_COUNT = 61  # -90, -87, ..., +90

ATLAS_WIDTH = 128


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


def write_glyph_png(path, width, height, levels):
    """2-bit indexed PNG with four white-to-transparent alpha levels."""
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff))
    ihdr = struct.pack('>IIBBBBB', width, height, 2, 3, 0, 0, 0)
    plte = b'\xff\xff\xff' * 4
    trns = bytes((0, 85, 170, 255))
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        row = levels[y * width:(y + 1) * width]
        for i in range(0, width, 4):
            b = 0
            for j in range(4):
                v = row[i + j] & 0x03 if i + j < width else 0
                b |= v << (6 - 2 * j)
            raw.append(b)
    blob = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr) +
            chunk(b'PLTE', plte) + chunk(b'tRNS', trns) +
            chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))
    open(path, 'wb').write(blob)


def glyph_codes():
    return sorted([ord(c) for c in CHARS if c != ' '] + [DEGREE])


def upright_centers(face):
    """Horizontal centre of each glyph's ink relative to the pen origin."""
    centers = {}
    identity = freetype.Matrix(0x10000, 0, 0, 0x10000)
    for code in glyph_codes():
        face.set_transform(identity, freetype.Vector(0, 0))
        face.load_char(chr(code), freetype.FT_LOAD_RENDER)
        bmp = face.glyph.bitmap
        if bmp.width and bmp.rows:
            centers[code] = face.glyph.bitmap_left + bmp.width / 2.0
    return centers


def render_rotated(face, code, centers, rot_deg):
    """Render one glyph at a Pebble rotation (positive = clockwise on screen)."""
    phi = math.radians(-rot_deg)
    c, s = math.cos(phi), math.sin(phi)
    face.set_transform(
        freetype.Matrix(int(c * 0x10000), int(-s * 0x10000),
                        int(s * 0x10000), int(c * 0x10000)),
        freetype.Vector(0, 0))
    face.load_char(chr(code), freetype.FT_LOAD_RENDER |
                   freetype.FT_LOAD_NO_HINTING)
    bmp = face.glyph.bitmap
    w, h = bmp.width, bmp.rows
    if not w or not h:
        return None
    left = face.glyph.bitmap_left
    top = face.glyph.bitmap_top

    # FreeType works in y-up coordinates; the anchor is the horizontal ink
    # centre on the cap-height midline.  Mirror y for the screen-down bitmap.
    ax = centers[code]
    ax_rot = ax * c - CAP_MID * s
    ay_rot = ax * s + CAP_MID * c
    dx = left - ax_rot
    dy = -top + ay_rot

    pitch = bmp.pitch
    levels = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            a = bmp.buffer[y * pitch + x]
            levels[y * w + x] = min(3, (a + 42) // 85)
    return {
        'w': w, 'h': h,
        'dx': int(math.floor(dx + 0.5)),
        'dy': int(math.floor(dy + 0.5)),
        'levels': levels,
    }


def pack_atlas(glyphs):
    """Shelf-pack glyph sprites left to right, shortest atlas height wins."""
    order = sorted(glyphs, key=lambda code: (-glyphs[code]['h'],
                                             -glyphs[code]['w'], code))
    place = {}
    x = y = row_h = 0
    used_w = 0
    for code in order:
        g = glyphs[code]
        w, h = g['w'], g['h']
        if x + w > ATLAS_WIDTH:
            y += row_h
            x = 0
            row_h = 0
        place[code] = (x, y)
        x += w
        row_h = max(row_h, h)
        used_w = max(used_w, x)
    y += row_h
    width = ((used_w + 7) // 8) * 8
    height = ((y + 1) // 2) * 2
    return width, height, place


def main():
    os.makedirs(IMG_DIR, exist_ok=True)
    os.makedirs(os.path.dirname(HEADER), exist_ok=True)

    face = freetype.Face(TTF)
    face.set_pixel_sizes(0, PIXEL_HEIGHT)
    centers = upright_centers(face)
    codes = glyph_codes()

    atlases = []
    for angle_index in range(ANGLE_COUNT):
        rot = ANGLE_MIN + angle_index * ANGLE_STEP
        glyphs = {}
        for code in codes:
            glyph = render_rotated(face, code, centers, rot)
            if glyph:
                glyphs[code] = glyph
        width, height, place = pack_atlas(glyphs)
        if width > 255 or height > 255:
            raise RuntimeError('atlas too large: %dx%d' % (width, height))
        levels = bytearray(width * height)
        metrics = []
        for code in codes:
            glyph = glyphs.get(code)
            if not glyph:
                metrics.append((0, 0, 0, 0, 0, 0))
                continue
            px, py = place[code]
            w, h = glyph['w'], glyph['h']
            dx, dy = glyph['dx'], glyph['dy']
            if not (-128 <= dx <= 127 and -128 <= dy <= 127):
                raise RuntimeError('glyph offset out of range: %r' %
                                   ((code, dx, dy),))
            for row in range(h):
                start = (py + row) * width + px
                levels[start:start + w] = \
                    glyph['levels'][row * w:(row + 1) * w]
            metrics.append((px, py, w, h, dx, dy))
        write_glyph_png(os.path.join(IMG_DIR, 'bz_a%02d.png' % angle_index),
                        width, height, levels)
        atlases.append((width, height, metrics))

    out = ['// Generated by tools/gen_bitmap_fonts.py -- do not edit.',
           '#pragma once',
           '#include <pebble.h>',
           '',
           '#define BEZEL_ANGLE_COUNT %d' % ANGLE_COUNT,
           '#define BEZEL_ANGLE_MIN (%d)' % ANGLE_MIN,
           '#define BEZEL_ANGLE_STEP %d' % ANGLE_STEP,
           '#define BEZEL_GLYPH_COUNT %d' % len(codes),
           '',
           'typedef struct {',
           '  uint8_t x, y;',
           '  uint8_t w, h;',
           '  int8_t dx, dy;',
           '} BezelGlyphMetric;',
           '',
           'static const uint16_t s_bezel_codes[BEZEL_GLYPH_COUNT] = {']
    out.append('  ' + ', '.join(str(c) for c in codes))
    out.append('};')
    out.append('')
    out.append('static const uint32_t '
               's_bezel_atlas_resources[BEZEL_ANGLE_COUNT] = {')
    for i in range(ANGLE_COUNT):
        out.append('  RESOURCE_ID_BZ_A%d,' % i)
    out.append('};')
    out.append('')
    out.append('static const uint8_t '
               's_bezel_atlas_w[BEZEL_ANGLE_COUNT] = {')
    out.append('  ' + ', '.join(str(a[0]) for a in atlases))
    out.append('};')
    out.append('static const uint8_t '
               's_bezel_atlas_h[BEZEL_ANGLE_COUNT] = {')
    out.append('  ' + ', '.join(str(a[1]) for a in atlases))
    out.append('};')
    out.append('')
    out.append('static const BezelGlyphMetric '
               's_bezel_metrics[BEZEL_ANGLE_COUNT][BEZEL_GLYPH_COUNT] = {')
    for i, (_, _, metrics) in enumerate(atlases):
        out.append('  {  // %+d deg' % (ANGLE_MIN + i * ANGLE_STEP))
        for m in metrics:
            out.append('    {%d, %d, %d, %d, %d, %d},' % m)
        out.append('  },')
    out.append('};')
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

    print('wrote %d Rajdhani glyph atlases at %dpx' %
          (ANGLE_COUNT, PIXEL_HEIGHT))


if __name__ == '__main__':
    main()
