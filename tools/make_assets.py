#!/usr/bin/env python3
"""
Developer tool: (re)build the runtime assets in assets/.  NOT needed to build
or run the game — the generated BMPs are committed.  Requires Pillow.

  python3 tools/make_assets.py <kenney_1bit_pack_dir> [font.ttf]

Outputs
  assets/tiles.bmp   Kenney 1-Bit Pack "colored_transparent_packed" sheet
                     (48x22 cells of 16x16), transparency -> magenta color key.
  assets/font.bmp    16x6 grid of ASCII 32..127 glyphs, white on magenta.
  assets/preview_registry.png  contact sheet of every registry symbol -> sprite
                     (regenerate with: python3 tools/make_assets.py --preview)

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


def parse_defs():
    rows = []
    for fname, macros in (("terrain.def", ("BASE", "COVER", "FEATURE")), ("entities.def", ("ENTITY",))):
        with open(os.path.join(ROOT, "src", "world", fname)) as f:
            for line in f:
                m = re.match(r"(\w+)\((.*)\)\s*$", line.strip())
                if not m or m.group(1) not in macros:
                    continue
                macro = m.group(1)
                m = re.match(r"\w+\((.*)\)\s*$", line.strip())
                parts = re.findall(r"\s*('(?:\\.|[^'])'|\"[^\"]*\"|[^,]+?)\s*(?:,|$)", m.group(1))
                raw = parts[1]
                glyph = raw[1:-1].replace("\\'", "'").replace("\\\\", "\\")  # strip quotes, unescape
                name = parts[3].strip('"')
                if macro in ("BASE", "COVER", "FEATURE"):
                    col, row = int(parts[4]), int(parts[5])
                    bg = tuple(int(v) for v in parts[6:9])
                    if macro != "BASE" and int(parts[9]) == 0:
                        bg = None
                    name = f"{name} ({macro.lower()})"
                else:
                    col, row, bg = int(parts[5]), int(parts[6]), None
                rows.append((glyph, name, col, row, bg))
    return rows


def preview():
    sheet = Image.open(os.path.join(ASSETS, "tiles.bmp")).convert("RGB")
    rows = parse_defs()
    per_col = 22
    cols = (len(rows) + per_col - 1) // per_col
    W, H = cols * 260, per_col * 36 + 10
    out = Image.new("RGB", (W, H), (71, 45, 60))
    d = ImageDraw.Draw(out)
    for i, (g, name, c, r, bg) in enumerate(rows):
        x, y = (i // per_col) * 260 + 8, (i % per_col) * 36 + 6
        fill = bg if bg else (71, 45, 60)
        if c < 0:
            tile = Image.new("RGBA", (16, 16), fill + (255,))
        else:
            tile = sheet.crop((c * 16, r * 16, c * 16 + 16, r * 16 + 16)).convert("RGBA")
        px = tile.load()
        for yy in range(16):
            for xx in range(16):
                if px[xx, yy][:3] == KEY:
                    px[xx, yy] = fill + (255,)
        out.paste(tile.resize((32, 32), Image.NEAREST), (x, y))
        d.text((x + 40, y + 10), f"{g}  {name}", fill=(255, 255, 200))
    p = os.path.join(ASSETS, "preview_registry.png")
    out.save(p)
    print("wrote", p)


if __name__ == "__main__":
    os.makedirs(ASSETS, exist_ok=True)
    if len(sys.argv) >= 2 and sys.argv[1] == "--preview":
        preview()
        sys.exit(0)
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    build_tiles(sys.argv[1])
    build_font(sys.argv[2] if len(sys.argv) > 2 else
               "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf")
    preview()
