#!/usr/bin/env python3
"""Generate Billy Frontier's on-screen touch button sprites.

The keys copy the look of the game's own duel arrow keys (Data/Sprites/duel):
a brushed-steel, beveled square key carrying a glossy red, black-outlined glyph
whose left half catches the light. Output: Data/Sprites/touch/touchNNN.png, in
the order of the TOUCH_SObjType_* enum in Source/Headers/sobjtypes.h.

Usage: python3 tools/generate_touch_sprites.py [output_dir]
Requires Pillow. The output is deterministic for a given Pillow version.
"""

import math
import os
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

OUT_SIZE = 256          # final texture size (square)
SS = 4                  # supersampling factor
W = OUT_SIZE * SS       # working canvas size
U = W / 512.0           # glyph coordinates below are authored on a 512 grid

# Order must match TOUCH_SObjType_* in Source/Headers/sobjtypes.h
SPRITES = [
    "pause",
    "duck",
    "turn_left",
    "turn_right",
    "continue",
    "move_left",
    "move_right",
    "jump",
    "arrow_up",
    "arrow_right",
    "arrow_down",
    "arrow_left",
]


def s(v):
    return v * U


def rounded_mask(inset, radius):
    m = Image.new("L", (W, W), 0)
    ImageDraw.Draw(m).rounded_rectangle([inset, inset, W - 1 - inset, W - 1 - inset], radius=radius, fill=255)
    return m


def gradient(size, stops, horizontal=False, diagonal=False):
    """Grayscale gradient image from a list of (t, value) stops."""
    w, h = size
    img = Image.new("L", size)
    px = img.load()
    for y in range(h):
        for x in range(w):
            if diagonal:
                t = (x + y) / float(w + h - 2)
            elif horizontal:
                t = x / float(w - 1)
            else:
                t = y / float(h - 1)
            for i in range(len(stops) - 1):
                t0, v0 = stops[i]
                t1, v1 = stops[i + 1]
                if t <= t1:
                    f = 0.0 if t1 == t0 else (t - t0) / (t1 - t0)
                    px[x, y] = int(round(v0 + (v1 - v0) * max(0.0, min(1.0, f))))
                    break
            else:
                px[x, y] = stops[-1][1]
    return img


def small_gradient(stops, horizontal=False, diagonal=False):
    # Build at low res and upscale (smooth and much faster than per-pixel at W).
    g = gradient((128, 128), stops, horizontal=horizontal, diagonal=diagonal)
    return g.resize((W, W), Image.BICUBIC)


def brushed_noise(seed):
    rnd = random.Random(seed)
    # Vertical brushing streaks: random column values stretched vertically, plus fine grain.
    cols = Image.new("L", (W // 2, 24))
    cols.putdata([rnd.randint(96, 160) for _ in range(cols.width * cols.height)])
    streaks = cols.resize((W, W), Image.BICUBIC).filter(ImageFilter.GaussianBlur(radius=SS * 0.6))
    grain = Image.new("L", (W // 4, W // 4))
    grain.putdata([rnd.randint(108, 148) for _ in range(grain.width * grain.height)])
    grain = grain.resize((W, W), Image.NEAREST).filter(ImageFilter.GaussianBlur(radius=SS * 0.5))
    return ImageChops.add(ImageChops.multiply(streaks, Image.new("L", (W, W), 200)), grain, scale=1.6, offset=-40)


def make_key(seed):
    """Beveled brushed-steel key body (RGBA)."""
    key = Image.new("RGBA", (W, W), (0, 0, 0, 0))

    outer_r = s(70)
    # 1) Dark outer rim (gives the key its crisp silhouette)
    rim = rounded_mask(s(6), outer_r)
    key.paste((28, 29, 30, 235), (0, 0), rim)

    # 2) Bevel ring: light from the top-left, shadow to the bottom-right
    bevel_mask = rounded_mask(s(14), outer_r - s(8))
    bevel = small_gradient([(0.0, 238), (0.40, 196), (0.58, 112), (1.0, 44)], diagonal=True)
    key.paste(Image.merge("RGBA", (bevel, bevel, ImageChops.add(bevel, Image.new("L", (W, W), 4)), Image.new("L", (W, W), 255))),
              (0, 0), bevel_mask)

    # 3) Recessed, slightly concave face of brushed steel: bright where it meets
    #    the bevel, darker toward the middle and the bottom
    face_mask = rounded_mask(s(60), outer_r - s(48))
    edge_glow = ImageChops.invert(face_mask).filter(ImageFilter.GaussianBlur(radius=s(34)))
    face = ImageChops.add(Image.new("L", (W, W), 112), ImageChops.multiply(edge_glow, Image.new("L", (W, W), 150)))
    face = ImageChops.multiply(face, small_gradient([(0.0, 255), (0.55, 232), (1.0, 196)]))
    noise = brushed_noise(seed)
    face = ImageChops.add(face, noise, scale=1.0, offset=-128)
    face_rgb = Image.merge("RGBA", (face, ImageChops.add(face, Image.new("L", (W, W), 3)),
                                    ImageChops.add(face, Image.new("L", (W, W), 6)), Image.new("L", (W, W), 255)))
    key.paste(face_rgb, (0, 0), face_mask)

    # 4) Thin dark groove where the face meets the bevel (top/left a little darker)
    groove = ImageChops.subtract(rounded_mask(s(55), outer_r - s(43)), face_mask)
    key.paste((70, 72, 73, 255), (0, 0), groove)
    return key


def arrow_up_poly(cx=256, top=104, bottom=410, head_w=300, head_h=150, shaft_w=124):
    return [
        (cx, top),
        (cx + head_w / 2, top + head_h),
        (cx + shaft_w / 2, top + head_h),
        (cx + shaft_w / 2, bottom),
        (cx - shaft_w / 2, bottom),
        (cx - shaft_w / 2, top + head_h),
        (cx - head_w / 2, top + head_h),
    ]


def poly_mask(points):
    m = Image.new("L", (W, W), 0)
    ImageDraw.Draw(m).polygon([(s(x), s(y)) for x, y in points], fill=255)
    return m


def rect(m, x0, y0, x1, y1, r=10):
    ImageDraw.Draw(m).rounded_rectangle([s(x0), s(y0), s(x1), s(y1)], radius=s(r), fill=255)


def glyph_mask(name):
    m = Image.new("L", (W, W), 0)
    d = ImageDraw.Draw(m)

    if name == "pause":
        rect(m, 168, 128, 232, 384, 12)
        rect(m, 280, 128, 344, 384, 12)

    elif name in ("arrow_up", "arrow_right", "arrow_down", "arrow_left", "move_left", "move_right"):
        m = poly_mask(arrow_up_poly())
        turns = {"arrow_up": 0, "arrow_left": 90, "arrow_down": 180, "arrow_right": 270,
                 "move_left": 90, "move_right": 270}[name]
        if turns:
            m = m.rotate(turns, resample=Image.NEAREST)

    elif name == "duck":
        # Down arrow pressing onto the ground line: get down!
        m = poly_mask(arrow_up_poly(top=104, bottom=330, head_w=270, head_h=128, shaft_w=110)).rotate(180, resample=Image.NEAREST)
        # rotate() mirrors the arrow to the bottom; shift it back up so the bar fits beneath
        m = ImageChops.offset(m, 0, int(-s(78)))
        rect(m, 120, 352, 392, 404, 14)

    elif name == "jump":
        # Up arrow springing off the ground line
        m = poly_mask(arrow_up_poly(top=96, bottom=310, head_w=270, head_h=128, shaft_w=110))
        rect(m, 120, 352, 392, 404, 14)

    elif name == "continue":
        # Two stacked chevrons: walk on to the next stop
        for top in (110, 236):
            chevron = [(256, top), (396, top + 120), (396, top + 186), (256, top + 66), (116, top + 186), (116, top + 120)]
            d.polygon([(s(x), s(y)) for x, y in chevron], fill=255)

    elif name in ("turn_left", "turn_right"):
        # Over-the-top U-turn arrow; drawn as "turn left", mirrored for right
        cx, cy, r, thick = 272, 300, 128, 62
        box = [s(cx - r), s(cy - r), s(cx + r), s(cy + r)]
        d.arc(box, start=180, end=360, fill=255, width=int(s(thick)))
        # straight leg down on the right so the arrow reads as a U-turn
        rect(m, cx + r - thick, cy - 2, cx + r, cy + 76, 6)
        # arrowhead on the left end, pointing down
        hx = cx - r + thick / 2
        head = [(hx - 92, cy - 8), (hx + 92, cy - 8), (hx, cy + 112)]
        d.polygon([(s(x), s(y)) for x, y in head], fill=255)
        if name == "turn_right":
            m = m.transpose(Image.FLIP_LEFT_RIGHT)

    else:
        raise ValueError(name)

    return m


def shade_glyph(mask):
    """Glossy red fill: bright left half, darker right half, like the duel arrows."""
    bbox = mask.getbbox()
    x0, y0, x1, y1 = bbox
    split = (x0 + x1) // 2

    r = Image.new("L", (W, W), 0)
    g = Image.new("L", (W, W), 0)
    rd = ImageDraw.Draw(r)
    gd = ImageDraw.Draw(g)
    span = max(1, x1 - x0)
    for x in range(x0, x1 + 1):
        t = (x - x0) / span
        if x < split:
            red = int(250 - 30 * t)
            green = int(34 - 40 * t) if t < 0.85 else 0
        else:
            red = int(196 - 50 * (t - 0.5) * 2)
            green = 0
        rd.line([(x, y0), (x, y1)], fill=max(0, min(255, red)))
        gd.line([(x, y0), (x, y1)], fill=max(0, min(255, green)))

    # Specular highlight along the top of the glyph
    top_light = small_gradient([(0.0, 60), (0.35, 0), (1.0, 0)])
    r = ImageChops.add(r, top_light)
    g = ImageChops.add(g, ImageChops.multiply(top_light, Image.new("L", (W, W), 128)))
    b = ImageChops.multiply(g, Image.new("L", (W, W), 200))

    rgba = Image.merge("RGBA", (r, g, b, mask))
    return rgba


def make_sprite(name, index):
    key = make_key(seed=1000 + index)

    mask = glyph_mask(name)

    # Soft drop shadow into the steel face
    shadow = ImageChops.offset(mask, int(s(8)), int(s(10))).filter(ImageFilter.GaussianBlur(radius=s(9)))
    key.paste((0, 0, 0, 255), (0, 0), ImageChops.multiply(shadow, Image.new("L", (W, W), 150)))

    # Black outline
    outline = mask.filter(ImageFilter.MaxFilter(size=(int(s(10)) | 1)))
    key.paste((8, 4, 4, 255), (0, 0), outline)

    # Red glyph
    glyph = shade_glyph(mask)
    key.alpha_composite(glyph)

    return key.resize((OUT_SIZE, OUT_SIZE), Image.LANCZOS)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "Data", "Sprites", "touch")
    os.makedirs(out_dir, exist_ok=True)
    for i, name in enumerate(SPRITES):
        img = make_sprite(name, i)
        path = os.path.join(out_dir, "touch%03d.png" % i)
        img.save(path, optimize=True)
        print("wrote", path, "(%s)" % name)


if __name__ == "__main__":
    main()
