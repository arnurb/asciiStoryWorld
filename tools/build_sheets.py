#!/usr/bin/env python3
"""
Developer tool: build the runtime tile sheets from the CC0 sources in
assets/src. NOT needed to build or run the game (outputs are committed).
Requires Pillow.

    python3 tools/build_sheets.py

Outputs (all 16x16 cells, no margins, magenta colour key, loaded by SDL_LoadBMP):
  assets/rpg.bmp    Kenney Roguelike/RPG pack, repacked (57 x 31 cells)   sheet 1
  assets/caves.bmp  Kenney Roguelike Caves & Dungeons pack (29 x 18)      sheet 2
  assets/gen.bmp    tiles generated here from those textures (8 x 10)     sheet 3
(sheet 0 is assets/tiles.bmp, the Kenney 1-Bit Pack, built by make_assets.py)

gen.bmp layout (col, row) — referenced from src/world/terrain.def:
  row 0  grass   density 0..3 (cols 0-3, sparse -> full), second mask set (cols 4-7)
  row 1  snow    density 0..3, second set
  row 2  moss    density 0..3, second set
  row 3  deep water(0) ice(1) gravel(2) tilled soil(3) carpet(4) bridge(5) sprouts(6) wheat(7)
  row 4  stone wall(0) broken stone wall(1) stone window(2) wood wall(3)
         broken wood wall(4) wood window(5) rubble(6)
  row 5  tall grass(0), flower beds red(1) white(2) blue(3) yellow(4),
         rock wall(5) rock wall b(6) cliff(7)
  row 6  cliff b(0) hedge(1) brick wall(2) brick window(3) plaster wall(4)
         plaster window(5) sandstone wall(6) sandstone window(7)
  row 7  brick floor(0) tile floor(1) sandstone floor(2) straw(3) ash(4)
         embers(5) blood(6) statue(7)
  row 8  well(0) cart(1) hay bale(2) tent(3) rowboat(4) lamp post(5) woodpile(6) sacks(7)
  row 9  scarecrow(0) trough(1)
"""
import os
import random

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(ROOT, "assets")
KEY = (255, 0, 255)
T = 16


def repack(src, dst, margin=1):
    im = Image.open(src).convert("RGBA")
    cols = (im.width + margin) // (T + margin)
    rows = (im.height + margin) // (T + margin)
    out = Image.new("RGBA", (cols * T, rows * T), (0, 0, 0, 0))
    for r in range(rows):
        for c in range(cols):
            x, y = c * (T + margin), r * (T + margin)
            out.paste(im.crop((x, y, x + T, y + T)), (c * T, r * T))
    save_keyed(out, dst)
    print(f"wrote {os.path.relpath(dst, ROOT)} ({cols}x{rows} cells)")
    return out


def save_keyed(im, dst):
    bg = Image.new("RGB", im.size, KEY)
    alpha = im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    bg.paste(im.convert("RGB"), (0, 0), alpha)
    bg.save(dst)


def cell(sheet, c, r):
    return sheet.crop((c * T, r * T, c * T + T, r * T + T)).copy()


def tint(im, mul, add=(0, 0, 0)):
    px = im.load()
    out = im.copy()
    po = out.load()
    for y in range(T):
        for x in range(T):
            r, g, b, a = px[x, y]
            po[x, y] = (min(255, int(r * mul[0] + add[0])), min(255, int(g * mul[1] + add[1])),
                        min(255, int(b * mul[2] + add[2])), a)
    return out


def blob_field(seed, res=3, jitter=0.05):
    """Smooth-ish 16x16 random field: coarse random grid, bilinear upsample, jitter."""
    rng = random.Random(seed)
    g = [[rng.random() for _ in range(res + 1)] for _ in range(res + 1)]
    f = [[0.0] * T for _ in range(T)]
    for y in range(T):
        for x in range(T):
            gx, gy = x / (T - 1) * res, y / (T - 1) * res
            ix, iy = min(int(gx), res - 1), min(int(gy), res - 1)
            tx, ty = gx - ix, gy - iy
            a = g[iy][ix] * (1 - tx) + g[iy][ix + 1] * tx
            b = g[iy + 1][ix] * (1 - tx) + g[iy + 1][ix + 1] * tx
            f[y][x] = a * (1 - ty) + b * ty + rng.uniform(-jitter, jitter)
    return f


def masked(tex, field, coverage):
    """Keep tex pixels whose field value ranks within `coverage` (0..1)."""
    vals = sorted(v for row in field for v in row)
    th = vals[min(len(vals) - 1, int(coverage * len(vals)))] if coverage < 1 else 9
    out = tex.copy()
    px = out.load()
    for y in range(T):
        for x in range(T):
            if field[y][x] > th:
                px[x, y] = (0, 0, 0, 0)
    return out


def densities(tex, seed):
    f = blob_field(seed)
    return [masked(tex, f, c) for c in (0.3, 0.55, 0.8, 1.0)]


def solid(rgb):
    return Image.new("RGBA", (T, T), rgb + (255,))


def speckle(im, rgb, n, seed):
    rng = random.Random(seed)
    px = im.load()
    for _ in range(n):
        x, y = rng.randrange(T), rng.randrange(T)
        if px[x, y][3]:
            px[x, y] = rgb + (255,)
    return im


def rect(im, x0, y0, x1, y1, rgb):
    px = im.load()
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            px[x, y] = rgb + (255,)


def wall(tex, cap_rgb):
    """Wall block: darkened texture, lit top face, dark foot shadow — so walls
    read clearly against floors of the same material."""
    w = tex.copy()
    rect(w, 0, 0, 15, 2, cap_rgb)               # lit top face
    rect(w, 0, 3, 15, 3, tuple(int(c * 0.55) for c in cap_rgb))
    rect(w, 0, 15, 15, 15, (34, 30, 30))        # shadow at the foot
    return w


def broken(w, seed):
    """Collapse the wall diagonally: the right/top part is gone (jagged edge),
    the left stump remains; a few fallen blocks lie at the foot."""
    rng = random.Random(seed)
    out = w.copy()
    px = out.load()
    for x in range(T):
        cut = int(2 + x * 0.85) + rng.randint(-1, 1)   # height of missing part grows to the right
        for y in range(min(T, cut)):
            px[x, y] = (0, 0, 0, 0)
    for (x, y) in ((11, 13), (12, 13), (13, 14), (9, 14), (14, 12)):
        px[x, y] = (110, 106, 104, 255)
    return out


def window(w, glass=(120, 180, 220)):
    out = w.copy()
    rect(out, 4, 6, 11, 12, (60, 40, 30))
    rect(out, 5, 7, 10, 11, glass)
    rect(out, 7, 7, 8, 11, (60, 40, 30))
    rect(out, 5, 7, 6, 8, (200, 230, 245))
    return out


def rubble(stone_tex, seed):
    f = blob_field(seed, res=4)
    r = masked(tint(stone_tex, (0.9, 0.9, 0.92)), f, 0.45)
    return speckle(r, (70, 66, 64), 10, seed)


def main():
    rpg = repack(os.path.join(A, "src", "kenney_rpg.png"), os.path.join(A, "rpg.bmp"))
    caves = repack(os.path.join(A, "src", "kenney_caves.png"), os.path.join(A, "caves.bmp"))

    gen = Image.new("RGBA", (8 * T, 10 * T), (0, 0, 0, 0))
    put = lambda im, c, r: gen.paste(im, (c * T, r * T))
    grass, dirt, stone, water = cell(rpg, 5, 0), cell(rpg, 6, 0), cell(rpg, 7, 0), cell(rpg, 0, 0)
    plank, brick = cell(rpg, 8, 2), cell(rpg, 6, 2)

    for v, sd in enumerate((11, 12)):
        for i, im in enumerate(densities(grass, sd)):
            put(im, 4 * v + i, 0)
    tall = masked(tint(grass, (0.7, 0.85, 0.6)), blob_field(5, res=8, jitter=0.15), 0.5)
    put(speckle(tall, (60, 110, 40), 20, 3), 0, 5)
    for i, petal in enumerate(((222, 64, 52), (244, 244, 240), (78, 140, 232), (246, 206, 60))):
        bed = grass.copy()
        rng = random.Random(70 + i)
        for _ in range(10):                     # flower clusters: 4 petals around a centre
            cx, cy = rng.randint(2, 13), rng.randint(2, 13)
            for dx, dy in ((0, -1), (-1, 0), (1, 0), (0, 1)):
                rect(bed, cx + dx, cy + dy, cx + dx, cy + dy, petal)
            rect(bed, cx, cy, cx, cy, (250, 220, 90) if i != 3 else (200, 110, 40))
            rect(bed, cx, cy + 2, cx, min(15, cy + 3), (60, 120, 50))   # stem
        put(bed, 1 + i, 5)

    snow = speckle(solid((236, 240, 248)), (212, 222, 238), 26, 7)
    for v, sd in enumerate((21, 22)):
        for i, im in enumerate(densities(snow, sd)):
            put(im, 4 * v + i, 1)
    moss = speckle(tint(grass, (0.62, 0.72, 0.42), (20, 10, 0)), (70, 90, 40), 18, 9)
    for v, sd in enumerate((31, 32)):
        for i, im in enumerate(densities(moss, sd)):
            put(im, 4 * v + i, 2)

    put(tint(water, (0.42, 0.55, 0.78)), 0, 3)                                   # deep water
    ice = tint(water, (0.45, 0.45, 0.45), (135, 140, 140))
    px = ice.load()
    for (x, y) in ((2, 3), (3, 4), (4, 4), (5, 5), (10, 9), (11, 10), (12, 10), (12, 11)):
        px[x, y] = (250, 252, 255, 255)
    put(ice, 1, 3)
    put(speckle(masked(stone, blob_field(41, 5), 0.55), (90, 86, 82), 12, 41), 2, 3)  # gravel
    soil = dirt.copy()
    for y in (2, 7, 12):
        rect(soil, 0, y, 15, y + 1, (78, 52, 34))
        rect(soil, 0, y + 2, 15, y + 2, (150, 110, 74))
    put(soil, 3, 3)
    carpet = solid((140, 36, 40))
    for k in (1, 14):
        rect(carpet, k, 1, k, 14, (210, 170, 70))
        rect(carpet, 1, k, 14, k, (210, 170, 70))
    rect(carpet, 7, 7, 8, 8, (210, 170, 70))
    put(carpet, 4, 3)
    bridge = solid((150, 104, 62))
    for y in (0, 4, 8, 12):
        rect(bridge, 0, y, 15, y, (92, 60, 36))
    rect(bridge, 0, 0, 0, 15, (80, 52, 30))
    rect(bridge, 15, 0, 15, 15, (80, 52, 30))
    put(bridge, 5, 3)
    sprouts = Image.new("RGBA", (T, T), (0, 0, 0, 0))
    for (x, y) in ((3, 4), (8, 4), (13, 4), (3, 10), (8, 10), (13, 10)):
        rect(sprouts, x, y, x, y + 2, (70, 150, 50))
        rect(sprouts, x - 1, y, x - 1, y, (110, 190, 70))
        rect(sprouts, x + 1, y + 1, x + 1, y + 1, (110, 190, 70))
    put(sprouts, 6, 3)
    wheat = Image.new("RGBA", (T, T), (0, 0, 0, 0))
    for x in range(1, 16, 3):
        rect(wheat, x, 3, x, 14, (180, 150, 60))
        rect(wheat, x - 1, 2, x + 1, 5, (230, 196, 90))
    put(wheat, 7, 3)

    sw = wall(tint(brick, (0.52, 0.52, 0.58)), (186, 186, 196))
    ww = wall(tint(plank, (0.5, 0.38, 0.32)), (160, 112, 72))
    put(sw, 0, 4)
    put(broken(sw, 51), 1, 4)
    put(window(sw), 2, 4)
    put(ww, 3, 4)
    put(broken(ww, 53), 4, 4)
    put(window(ww), 5, 4)
    put(rubble(stone, 55), 6, 4)

    # dark rock (cave walls) and sandstone cliffs, clearly darker than floors
    rock = tint(cell(caves, 9, 1), (0.42, 0.42, 0.46))
    rect(rock, 0, 0, 15, 1, (120, 120, 128))
    put(rock, 5, 5)
    put(tint(cell(caves, 10, 1), (0.38, 0.38, 0.42)), 6, 5)
    cliff = tint(cell(caves, 9, 6), (0.7, 0.6, 0.52))
    rect(cliff, 0, 0, 15, 1, (196, 150, 104))
    put(cliff, 7, 5)
    put(tint(cell(caves, 10, 6), (0.62, 0.52, 0.45)), 0, 6)

    # ---- round 3: hedges, more wall/floor materials, aftermath decals, statue
    hedge = speckle(tint(grass, (0.42, 0.62, 0.38)), (40, 80, 36), 40, 81)
    hedge = speckle(hedge, (110, 170, 80), 16, 82)
    rect(hedge, 0, 0, 15, 1, (120, 176, 90))
    rect(hedge, 0, 15, 15, 15, (24, 46, 22))
    put(hedge, 1, 6)
    brick = tint(cell(rpg, 5, 2), (1.0, 0.62, 0.5))
    bw = wall(tint(brick, (0.58, 0.56, 0.56)), (190, 116, 92))
    put(bw, 2, 6)
    put(window(bw), 3, 6)
    plaster = speckle(solid((226, 214, 186)), (204, 192, 166), 24, 83)
    for x in (0, 15):
        rect(plaster, x, 0, x, 15, (96, 64, 40))            # timber posts
    rect(plaster, 0, 8, 15, 8, (96, 64, 40))                # timber rail
    pw = wall(plaster, (238, 230, 210))
    put(pw, 4, 6)
    put(window(pw), 5, 6)
    sand_t = tint(cell(rpg, 7, 2), (0.9, 0.84, 0.72))
    snw = wall(tint(sand_t, (0.7, 0.64, 0.56)), (232, 208, 150))
    put(snw, 6, 6)
    put(window(snw), 7, 6)
    put(tint(cell(rpg, 5, 2), (1.05, 0.7, 0.6)), 0, 7)      # brick floor
    chk = solid((214, 206, 188))
    for y in range(T):
        for x in range(T):
            if ((x // 4) + (y // 4)) % 2:
                rect(chk, x, y, x, y, (150, 138, 120))
    put(chk, 1, 7)                                          # tile floor
    put(tint(cell(rpg, 7, 2), (1.02, 0.95, 0.8)), 2, 7)     # sandstone floor
    straw = solid((206, 176, 96))
    rng = random.Random(84)
    for _ in range(40):
        x, y = rng.randrange(T), rng.randrange(T)
        rect(straw, x, y, min(15, x + rng.randint(1, 3)), y, (168, 136, 60) if rng.random() < 0.5 else (236, 210, 130))
    put(straw, 3, 7)
    ash = speckle(solid((70, 64, 62)), (40, 36, 36), 50, 85)
    ash = speckle(ash, (110, 104, 100), 20, 86)
    put(ash, 4, 7)
    embers = Image.new("RGBA", (T, T), (0, 0, 0, 0))
    rng = random.Random(87)
    for _ in range(9):
        x, y = rng.randint(1, 14), rng.randint(1, 14)
        rect(embers, x - 1, y, x + 1, y, (40, 30, 28))
        rect(embers, x, y, x, y, (255, 140, 40) if rng.random() < 0.6 else (220, 50, 30))
    put(embers, 5, 7)
    blood = masked(solid((132, 18, 20)), blob_field(88, res=3, jitter=0.05), 0.3)
    blood = speckle(blood, (90, 10, 12), 8, 89)
    put(blood, 6, 7)
    statue = Image.new("RGBA", (T, T), (0, 0, 0, 0))
    rect(statue, 3, 12, 12, 15, (120, 116, 112))            # pedestal
    rect(statue, 3, 12, 12, 12, (170, 166, 160))
    rect(statue, 7, 1, 9, 3, (196, 192, 186))               # head
    rect(statue, 5, 4, 11, 8, (186, 182, 176))              # shoulders / torso
    rect(statue, 4, 5, 4, 9, (170, 166, 160))               # arms
    rect(statue, 12, 5, 12, 9, (150, 146, 140))
    rect(statue, 6, 9, 7, 11, (176, 172, 166))              # legs
    rect(statue, 9, 9, 10, 11, (150, 146, 140))
    rect(statue, 10, 4, 11, 8, (150, 146, 140))             # shaded side
    put(statue, 7, 7)

    # ---- outdoor set dressing
    def blank():
        return Image.new("RGBA", (T, T), (0, 0, 0, 0))
    def disc(im, cx, cy, r, rgb):
        for y in range(T):
            for x in range(T):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    rect(im, x, y, x, y, rgb)
    well = blank()
    disc(well, 7.5, 8.5, 6.5, (120, 116, 112)); disc(well, 7.5, 8.5, 4.5, (40, 90, 150)); disc(well, 6.5, 7.5, 1.5, (110, 170, 220))
    rect(well, 1, 1, 14, 2, (120, 80, 50)); rect(well, 2, 3, 2, 6, (90, 60, 36)); rect(well, 13, 3, 13, 6, (90, 60, 36))
    put(well, 0, 8)
    cart = blank()
    rect(cart, 2, 4, 13, 10, (150, 104, 62)); rect(cart, 2, 4, 13, 4, (186, 136, 86)); rect(cart, 3, 6, 12, 9, (120, 84, 48))
    rect(cart, 4, 6, 6, 7, (214, 186, 90)); rect(cart, 8, 7, 11, 8, (200, 70, 50))           # load
    disc(cart, 4, 12, 2, (60, 44, 30)); disc(cart, 11, 12, 2, (60, 44, 30))
    rect(cart, 13, 7, 15, 7, (110, 76, 44))
    put(cart, 1, 8)
    hay = blank()
    disc(hay, 7.5, 8, 6, (206, 172, 80)); disc(hay, 7.5, 8, 3, (230, 198, 110))
    rect(hay, 2, 8, 13, 8, (160, 128, 50)); rect(hay, 7, 2, 8, 14, (160, 128, 50))
    put(hay, 2, 8)
    tent = blank()
    for y in range(3, 14):
        half = (y - 3) * 7 // 10 + 1
        rect(tent, 8 - half, y, 7 + half, y, (214, 200, 160) if y % 3 else (190, 174, 132))
    rect(tent, 7, 8, 8, 13, (70, 50, 40)); rect(tent, 7, 1, 8, 3, (110, 80, 50))
    put(tent, 3, 8)
    boat = blank()
    for y in range(4, 13):
        w = 6 - abs(8 - y) // 2
        rect(boat, 8 - w, y, 7 + w, y, (140, 92, 52))
    for y in range(5, 12):
        w = 4 - abs(8 - y) // 2
        rect(boat, 8 - w, y, 7 + w, y, (178, 128, 80))
    rect(boat, 4, 8, 11, 8, (110, 70, 40))
    put(boat, 4, 8)
    lamp = blank()
    rect(lamp, 7, 5, 8, 15, (50, 48, 52)); rect(lamp, 5, 15, 10, 15, (50, 48, 52))
    rect(lamp, 5, 1, 10, 5, (50, 48, 52)); rect(lamp, 6, 2, 9, 4, (255, 214, 110))
    put(lamp, 5, 8)
    wood = blank()
    for (cx, cy) in ((4, 11), (8, 11), (12, 11), (6, 7), (10, 7), (8, 3)):
        disc(wood, cx, cy, 2.2, (130, 88, 50)); disc(wood, cx, cy, 1, (196, 150, 100))
    put(wood, 6, 8)
    sacks = blank()
    for (cx, cy, c) in ((5, 10, (196, 176, 130)), (11, 10, (180, 160, 116)), (8, 5, (206, 188, 144))):
        disc(sacks, cx, cy, 3.5, c); rect(sacks, cx - 1, cy - 4, cx + 1, cy - 3, (150, 130, 90))
    put(sacks, 7, 8)
    scare = blank()
    rect(scare, 7, 4, 8, 15, (110, 76, 44)); rect(scare, 2, 6, 13, 7, (110, 76, 44))
    rect(scare, 4, 5, 11, 11, (150, 60, 50)); disc(scare, 7.5, 3, 2.5, (214, 186, 110))
    rect(scare, 4, 0, 11, 1, (90, 70, 40))
    put(scare, 0, 9)
    trough = blank()
    rect(trough, 1, 5, 14, 11, (120, 84, 48)); rect(trough, 2, 6, 13, 10, (70, 130, 170)); rect(trough, 2, 6, 13, 6, (120, 180, 210))
    put(trough, 1, 9)

    save_keyed(gen, os.path.join(A, "gen.bmp"))
    gen.resize((gen.width * 4, gen.height * 4), Image.NEAREST).save(os.path.join(A, "src", "gen_preview.png"))
    print("wrote assets/gen.bmp (8x8 cells)")


if __name__ == "__main__":
    main()
