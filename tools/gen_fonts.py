#!/usr/bin/env python3
"""Генератор растровых шрифтов (4 бит/пиксель, сглаживание) для ELS.
Запуск: python3 gen_fonts.py  ->  ../firmware/Core/App/fonts.c
Нужен Pillow (pip install pillow). Шрифты DejaVu (свободная лицензия)."""
import os, sys
from PIL import ImageFont, Image, ImageDraw

FDIR = os.environ.get("FONTDIR", "/usr/share/fonts/truetype/dejavu")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "firmware", "Core", "App", "fonts.c")

TEXT = [c for c in range(0x20, 0x7F)] + [0x401] + list(range(0x410, 0x450)) + [0x451] + [
    0xAB, 0xB0, 0xB1, 0xB2, 0xB7, 0xBB, 0xD7, 0xD8, 0x2013, 0x2014, 0x2026, 0x2030, 0x2116,
    0x2190, 0x2191, 0x2192, 0x2193, 0x21BB, 0x21C4, 0x2300, 0x25A0, 0x25B2, 0x25B6, 0x25BC, 0x25C0,
    0x25CF, 0x2699, 0x26A0, 0x2713, 0x2715, 0x2630, 0x2759,
    0x2212, 0x2248, 0x2264, 0x2265, 0x203A, 0x232B, 0x2022]
DIGITS = [ord(c) for c in " +-.,:/%0123456789"] + [0x2212]

FONTS = [
    ("font_s",  "DejaVuSans.ttf",                 15, TEXT),
    ("font_m",  "DejaVuSans-Bold.ttf",            18, TEXT),
    ("font_l",  "DejaVuSans-Bold.ttf",            24, TEXT),
    ("font_xl", "DejaVuSansCondensed-Bold.ttf",   46, DIGITS),
]

def gen(name, file, size, cps, out):
    f = ImageFont.truetype(os.path.join(FDIR, file), size)
    asc, desc = f.getmetrics()
    from fontTools.ttLib import TTFont
    cmap = TTFont(os.path.join(FDIR, file)).getBestCmap()
    glyphs, bmp = [], bytearray()
    dig_adv = max(round(f.getlength(str(d))) for d in range(10))
    for cp in sorted(set(cps)):
        if cp not in cmap:
            continue
        ch = chr(cp)
        adv = round(f.getlength(ch))
        if 0x30 <= cp <= 0x39:
            adv = dig_adv
        x0, y0, x1, y1 = f.getbbox(ch)
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(bmp)
        if w and h:
            im = Image.new("L", (w, h), 0)
            ImageDraw.Draw(im).text((-x0, -y0), ch, font=f, fill=255)
            px = im.load()
            for y in range(h):
                for x in range(0, w, 2):
                    a = min(15, (px[x, y] + 8) >> 4)
                    b = min(15, (px[x + 1, y] + 8) >> 4) if x + 1 < w else 0
                    bmp.append((a << 4) | b)
        glyphs.append((cp, w, h, x0, y0, adv, off))
    out.append(f"static const uint8_t {name}_bmp[{len(bmp)}] = {{")
    for i in range(0, len(bmp), 24):
        out.append("    " + ",".join(f"0x{b:02X}" for b in bmp[i:i + 24]) + ",")
    out.append("};")
    out.append(f"static const glyph_t {name}_g[{len(glyphs)}] = {{")
    for g in glyphs:
        out.append("    {0x%04X,%d,%d,%d,%d,%d,%d}," % g)
    out.append("};")
    out.append(f"const font_t {name} = {{ {name}_g, {len(glyphs)}, {name}_bmp, {asc + desc}, {asc} }};\n")
    return len(bmp) + len(glyphs) * 12

def main():
    out = ["/* Сгенерировано tools/gen_fonts.py — не редактировать. Шрифты DejaVu. */",
           '#include "fonts.h"', ""]
    total = 0
    for args in FONTS:
        total += gen(*args, out)
    open(OUT, "w", encoding="utf-8").write("\n".join(out))
    print("fonts.c: %d байт данных" % total)

if __name__ == "__main__":
    main()
