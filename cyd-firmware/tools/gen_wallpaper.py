#!/usr/bin/env python3
"""Erzeugt src/wallpaper.h: Katzenfoto als weich abgedunkelter Hintergrund
(quer 320x240 und hochkant 240x320, RGB565). Aufruf: gen_wallpaper.py BILD"""
import sys
from PIL import Image, ImageFilter, ImageEnhance

src = Image.open(sys.argv[1]).convert("RGB")
out = open(sys.argv[2] if len(sys.argv) > 2 else "src/wallpaper.h", "w")
out.write("// Automatisch erzeugt (tools/gen_wallpaper.py) - Hintergrundbild Katze\n#pragma once\n#include <stdint.h>\n\n")


def make(w, h, name):
    sw, sh = src.size
    # mittig zuschneiden auf Seitenverhaeltnis
    if sw / sh > w / h:
        cw = int(sh * w / h); box = ((sw - cw) // 2, 0, (sw - cw) // 2 + cw, sh)
    else:
        ch = int(sw * h / w); box = (0, (sh - ch) // 2, sw, (sh - ch) // 2 + ch)
    im = src.crop(box).resize((w, h), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2))
    im = ImageEnhance.Color(im).enhance(1.15)
    px = im.load()
    for y in range(h):
        # oben und unten staerker abdunkeln (Uhr bzw. Kacheln gut lesbar)
        t = y / (h - 1)
        k = 0.42 + 0.18 * (1 - abs(t - 0.45) * 2)
        for x in range(w):
            r, g, b = px[x, y]
            # leicht kuehler Farbstich passend zum Design
            px[x, y] = (int(r * k * 0.92 + 6), int(g * k * 0.95 + 8), int(b * k + 18))
    vals = []
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            vals.append(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    out.write("static const uint16_t %s[%d] = {\n" % (name.split("/")[-1], w * h))
    for i in range(0, len(vals), 20):
        out.write(",".join(str(v) for v in vals[i:i + 20]) + ",\n")
    out.write("};\n\n")


make(320, 240, "WALL_LAND")
make(240, 320, "WALL_PORT")
