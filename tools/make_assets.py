#!/usr/bin/env python3
"""
Developer tool: (re)build the runtime assets in assets/.  NOT needed to build
or run the game — the generated BMPs are committed.  Requires Pillow.

  python3 tools/make_assets.py <kenney_1bit_pack_dir> [font.ttf]

Outputs
  assets/tiles.bmp   Kenney 1-Bit Pack "colored_transparent_packed" sheet
                     (48x22 cells of 16x16), transparency -> magenta color key.
  assets/font.bmp    16x6 grid of ASCII 32..127 glyphs, white on magenta.
  (the editor palette shows every registry symbol with its sprite;
   the RPG/caves/generated sheets are built by tools/build_sheets.py)

The game loads BMPs with SDL_LoadBMP, so no image library is needed at runtime.
"""
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, "assets")
KEY = (255, 0, 255)
FONT_CELL_W, FONT_CELL_H, FONT_PT = 10, 20, 16


def build_tiles(pack_dir):
    src = os.path.join(pack_dir, "Tilesheet", "colored_transparent_packed.png")
    im = Image.open(src).convert("RGBA")
    out = Image.new("RGB", im.size, KEY)
    out.paste(im, (0, 0), im)
    # make sure no real pixel accidentally equals the key
    out.save(os.path.join(ASSETS, "tiles.bmp"))
    lic = os.path.join(pack_dir, "License.txt")
    if os.path.exists(lic):
        with open(lic, encoding="utf-8", errors="replace") as f, \
                open(os.path.join(ASSETS, "LICENSE-kenney-1bit.txt"), "w") as g:
            g.write(f.read())
    print("wrote assets/tiles.bmp", im.size)


def build_font(ttf):
    font = ImageFont.truetype(ttf, FONT_PT)
    out = Image.new("RGB", (16 * FONT_CELL_W, 6 * FONT_CELL_H), KEY)
    for code in range(32, 128):
        i = code - 32
        cx, cy = (i % 16) * FONT_CELL_W, (i // 16) * FONT_CELL_H
        glyph = Image.new("L", (FONT_CELL_W, FONT_CELL_H), 0)
        d = ImageDraw.Draw(glyph)
        d.text((0, 0), chr(code) if code < 127 else " ", fill=255, font=font)
        for y in range(FONT_CELL_H):
            for x in range(FONT_CELL_W):
                if glyph.getpixel((x, y)) > 110:
                    out.putpixel((cx + x, cy + y), (255, 255, 255))
    out.save(os.path.join(ASSETS, "font.bmp"))
    print("wrote assets/font.bmp", out.size)


if __name__ == "__main__":
    os.makedirs(ASSETS, exist_ok=True)
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    build_tiles(sys.argv[1])
    build_font(sys.argv[2] if len(sys.argv) > 2 else
               "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf")
