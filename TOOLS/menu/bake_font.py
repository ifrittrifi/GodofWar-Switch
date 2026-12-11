#!/usr/bin/env python3
"""Membuat SOURCE/PLATFORM/switch/menu_font.h: glyph ASCII 32..126 (alpha 8-bit) dari font DejaVu (lisensi
Bitstream Vera/DejaVu, boleh disertakan) untuk menu awal. Pemakaian: bake_font.py <serif-bold.ttf> <sans.ttf> <keluar.h>"""
import sys
from PIL import Image, ImageDraw, ImageFont

def bake(path, size, name):
    font = ImageFont.truetype(path, size)
    asc, desc = font.getmetrics()
    data, glyphs = [], []
    for ch in range(32, 127):
        c = chr(ch)
        l, t, r, b = font.getbbox(c)
        adv = round(font.getlength(c))
        w, h = max(r - l, 0), max(b - t, 0)
        img = Image.new('L', (max(w, 1), max(h, 1)), 0)
        if w and h:
            ImageDraw.Draw(img).text((-l, -t), c, font=font, fill=255)
        off = len(data)
        data.extend(img.tobytes() if w and h else b'')
        glyphs.append((off, w, h, l, t, adv))
    out = [f'static const unsigned char {name}_px[{max(len(data),1)}] = {{']
    for i in range(0, len(data), 32):
        out.append(''.join(f'{v},' for v in data[i:i+32]))
    out.append('};')
    out.append(f'static const MenuGlyph {name}_glyph[95] = {{')
    for g in glyphs:
        out.append('{%d,%d,%d,%d,%d,%d},' % g)
    out.append('};')
    out.append(f'static const MenuFont {name} = {{ {name}_px, {name}_glyph, {asc}, {asc + desc} }};')
    return '\n'.join(out)

serif, sans, dst = sys.argv[1:4]
parts = ['/* dibuat TOOLS/menu/bake_font.py dari font DejaVu (lisensi DejaVu/Bitstream Vera) — jangan diubah manual */',
         '#pragma once',
         'typedef struct { unsigned off; unsigned short w, h; short x, y, adv; } MenuGlyph;',
         'typedef struct { const unsigned char *px; const MenuGlyph *g; int ascent, height; } MenuFont;',
         bake(serif, 56, 'font_title'), bake(serif, 34, 'font_card'), bake(sans, 22, 'font_text')]
open(dst, 'w').write('\n'.join(parts) + '\n')
