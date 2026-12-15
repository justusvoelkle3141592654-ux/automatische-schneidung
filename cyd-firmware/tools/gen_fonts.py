#!/usr/bin/env python3
"""Erzeugt kantengeglaettete 4-Bit-Schriften (Inter, SIL OFL) als C-Header.

Aufruf:  python3 tools/gen_fonts.py   (schreibt src/fonts_data.h)
"""
import os
from PIL import Image, ImageDraw, ImageFont

FONT_DIR = "/usr/share/fonts/opentype/inter"
OUT = os.path.join(os.path.dirname(__file__), "..", "src", "fonts_data.h")

BASE = "".join(chr(c) for c in range(32, 127))
EXTRA = "ÄÖÜäöüß°€–—„“”‘’…×÷±·éèêáàâóòôúùûçñÉÈíìîïëЁ"
EXTRA = EXTRA.replace("Ё", "") + "←→↑↓▶"
FULL = BASE + EXTRA
DIGITS = " 0123456789:.,-+%°/"

# name, datei, pixelgroesse, zeichensatz
FONTS = [
    ("F_SMALL", "Inter-Medium.otf", 11, FULL),
    ("F_BODY", "Inter-Regular.otf", 13, FULL),
    ("F_BODYB", "Inter-SemiBold.otf", 13, FULL),
    ("F_MED", "Inter-SemiBold.otf", 16, FULL),
    ("F_TITLE", "Inter-Bold.otf", 20, FULL),
    ("F_LARGE", "InterDisplay-Bold.otf", 30, FULL),
    ("F_HUGE", "InterDisplay-SemiBold.otf", 52, DIGITS),
]


def gen(name, file, size, chars):
    font = ImageFont.truetype(os.path.join(FONT_DIR, file), size)
    ascent, descent = font.getmetrics()
    glyphs = []
    bits = bytearray()
    for ch in sorted(set(chars), key=ord):
        try:
            adv = int(round(font.getlength(ch)))
        except Exception:
            continue
        W, H = size * 3, size * 3
        img = Image.new("L", (W, H), 0)
        d = ImageDraw.Draw(img)
        ox, oy = size, size * 2  # Ursprung = Grundlinie
        d.text((ox, oy), ch, font=font, fill=255, anchor="ls")
        bbox = img.getbbox()
        if bbox is None:
            glyphs.append((ord(ch), 0, 0, 0, 0, adv, len(bits)))
            continue
        x0, y0, x1, y1 = bbox
        crop = img.crop(bbox)
        w, h = crop.size
        px = list(crop.tobytes())
        off = len(bits)
        # 4 Bit pro Pixel, Zeilen auf ganze Bytes aufgefuellt
        for r in range(h):
            row = px[r * w:(r + 1) * w]
            for i in range(0, w, 2):
                a = (row[i] + 8) // 17
                b = (row[i + 1] + 8) // 17 if i + 1 < w else 0
                bits.append((min(a, 15) << 4) | min(b, 15))
        glyphs.append((ord(ch), w, h, x0 - ox, y0 - oy, adv, off))
    return ascent, descent, glyphs, bits


def main():
    out = ["// Automatisch erzeugt von tools/gen_fonts.py - nicht von Hand bearbeiten.",
           "// Schrift: Inter (SIL Open Font License 1.1)",
           "#pragma once", '#include "gfx.h"', ""]
    for name, file, size, chars in FONTS:
        asc, desc, glyphs, bits = gen(name, file, size, chars)
        out.append(f"static const uint8_t {name}_bits[] PROGMEM = {{")
        for i in range(0, len(bits), 24):
            out.append("  " + ",".join(str(b) for b in bits[i:i + 24]) + ",")
        out.append("};")
        out.append(f"static const Glyph {name}_glyphs[] PROGMEM = {{")
        for (cp, w, h, xo, yo, adv, off) in glyphs:
            out.append(f"  {{{cp},{w},{h},{xo},{yo},{adv},{off}}},")
        out.append("};")
        out.append(f"const Font {name} = {{ {name}_bits, {name}_glyphs, {len(glyphs)}, "
                   f"{asc}, {desc}, {asc + desc} }};")
        out.append("")
        print(f"{name}: {len(glyphs)} Glyphen, {len(bits)} Bytes")
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
