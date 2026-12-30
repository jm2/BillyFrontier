#!/usr/bin/env python3
"""Checks that the on-screen touch button sprites match the code that draws them.

- Data/Sprites/touch holds exactly one touchNNN.png per TOUCH_SObjType_* entry
  (Source/Headers/sobjtypes.h), numbered without gaps.
- Each is a square, power-of-two, 8-bit RGBA PNG with transparent corners
  (the keys are rounded squares drawn over the 3D scene).
- tools/generate_touch_sprites.py lists its sprites in the same order as the enum.
- Sprites.c registers the "touch" group with TOUCH_SObjType_COUNT entries.

Standard library only. Usage: TouchSpriteTests.py <source dir>
"""

import os
import re
import struct
import sys
import zlib


def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)


def enum_names(sobjtypes_text):
    m = re.search(r"enum\s*\{([^}]*TOUCH_SObjType_COUNT[^}]*)\}", sobjtypes_text)
    if not m:
        fail("TOUCH_SObjType enum not found in sobjtypes.h")
    names = re.findall(r"TOUCH_SObjType_(\w+)", m.group(1))
    if not names or names[-1] != "COUNT":
        fail("TOUCH_SObjType enum must end with TOUCH_SObjType_COUNT")
    if "=" in m.group(1):
        fail("TOUCH_SObjType enum must not assign explicit values (sprite files are numbered by position)")
    return names[:-1]


def read_png(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        fail("%s is not a PNG" % path)
    pos = 8
    ihdr = None
    idat = b""
    while pos < len(data):
        length, ctype = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if ctype == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif ctype == b"IDAT":
            idat += body
        elif ctype == b"IEND":
            break
        pos += 12 + length
    if ihdr is None:
        fail("%s has no IHDR" % path)
    return ihdr, idat


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def decode_rgba(width, height, idat):
    raw = zlib.decompress(idat)
    stride = width * 4
    rows = []
    prev = bytearray(stride)
    pos = 0
    for _ in range(height):
        ftype = raw[pos]
        line = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = prev[i]
            c = prev[i - 4] if i >= 4 else 0
            if ftype == 1:
                line[i] = (line[i] + a) & 0xFF
            elif ftype == 2:
                line[i] = (line[i] + b) & 0xFF
            elif ftype == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 0xFF
            elif ftype == 4:
                line[i] = (line[i] + paeth(a, b, c)) & 0xFF
            elif ftype != 0:
                fail("unknown PNG filter %d" % ftype)
        rows.append(line)
        prev = line
    return rows


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")

    with open(os.path.join(src, "Source", "Headers", "sobjtypes.h")) as f:
        names = enum_names(f.read())

    # Sprite group registration
    with open(os.path.join(src, "Source", "3D", "Sprites.c")) as f:
        sprites_c = f.read()
    if not re.search(r'\[SPRITE_GROUP_TOUCH\]\s*=\s*\{\s*"touch"\s*,\s*TOUCH_SObjType_COUNT\s*\}', sprites_c):
        fail('Sprites.c must register [SPRITE_GROUP_TOUCH] = {"touch", TOUCH_SObjType_COUNT}')

    # Generator order matches the enum
    with open(os.path.join(src, "tools", "generate_touch_sprites.py")) as f:
        gen = f.read()
    m = re.search(r"SPRITES\s*=\s*\[(.*?)\]", gen, re.S)
    if not m:
        fail("SPRITES list not found in tools/generate_touch_sprites.py")
    gen_names = re.findall(r'"(\w+)"', m.group(1))
    expected = [re.sub(r"(?<!^)(?=[A-Z])", "_", n).lower() for n in names]
    if gen_names != expected:
        fail("generator order %s does not match enum %s" % (gen_names, expected))

    # Files on disk
    sprite_dir = os.path.join(src, "Data", "Sprites", "touch")
    files = sorted(fn for fn in os.listdir(sprite_dir) if not fn.startswith("."))
    wanted = ["touch%03d.png" % i for i in range(len(names))]
    if files != wanted:
        fail("Data/Sprites/touch has %s, expected %s" % (files, wanted))

    for fn, name in zip(wanted, names):
        path = os.path.join(sprite_dir, fn)
        (w, h, depth, color, _, _, interlace), idat = read_png(path)
        if w != h or w & (w - 1) or w < 64:
            fail("%s (%s) is %dx%d; touch sprites must be square powers of two >= 64" % (fn, name, w, h))
        if depth != 8 or color != 6:
            fail("%s (%s) must be 8-bit RGBA (got depth %d, color type %d)" % (fn, name, depth, color))
        if interlace:
            fail("%s (%s) must not be interlaced" % (fn, name))
        rows = decode_rgba(w, h, idat)
        for (x, y) in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
            if rows[y][x * 4 + 3] != 0:
                fail("%s (%s) corner (%d,%d) must be transparent" % (fn, name, x, y))
        cx = w // 2
        if rows[h // 2][cx * 4 + 3] != 255:
            fail("%s (%s) center must be opaque" % (fn, name))

    print("touch_sprites: %d sprites OK" % len(names))


if __name__ == "__main__":
    main()
