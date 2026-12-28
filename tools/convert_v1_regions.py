#!/usr/bin/env python3
"""Convert REGION v1 files (one glyph per terrain type) to REGION v2 (class
glyphs + cover_types:/feature_types: grids). Lossless; rewrites in place.
  python3 tools/convert_v1_regions.py FILE.txt [...]
Files containing a combined grid: section are converted glyph by glyph (types
inside a combined grid fall back to their class default)."""
import sys

V1 = {'.': 'dirt', ':': 'sand', '0': 'stone', '~': 'water', '8': 'deep_water', '{': 'lava', 'm': 'mud', '}': 'ice', ',': 'grass', ']': 'snow', 'M': 'moss', "'": 'gravel', ';': 'tilled_soil', '_': 'floor', 'Q': 'cobblestone', 'K': 'stone_floor', 'k': 'brick_floor', 'q': 'tile_floor', 'z': 'sandstone_floor', 'x': 'straw', 'a': 'ash', 'E': 'carpet', '"': 'tall_grass', '*': 'flowers', 'T': 'tree', 'P': 'pine', '&': 'bush', 'v': 'willow', 'U': 'palm', 'Y': 'dead_tree', 'V': 'cactus', '9': 'mushrooms', 'R': 'stones', '^': 'boulder', '6': 'crop_sprouts', '7': 'crops', '#': 'stone_wall', '1': 'stone_wall_broken', '4': 'stone_window', 'O': 'stained_window', 'W': 'wood_wall', '2': 'wood_wall_broken', '5': 'wood_window', '3': 'rubble', 'h': 'hedge', 'J': 'brick_wall', 'j': 'brick_window', 'I': 'plaster_wall', 'p': 'plaster_window', 'y': 'sandstone_wall', 't': 'sandstone_window', 'e': 'embers', 'l': 'blood', 'X': 'cliff', 'Z': 'rock_wall', '+': 'door', '/': 'door_open', 'D': 'door_locked', '|': 'fence', '[': 'gate', '<': 'gate_open', '=': 'bridge'}  # v1 glyph -> terrain id
V2 = {'dirt': ('.', 'd', True), 'sand': (':', 's', True), 'stone': ('0', 'r', True), 'water': ('~', 'w', True), 'deep_water': ('8', 'd', True), 'lava': ('{', 'l', True), 'mud': ('m', 'm', True), 'ice': ('}', 'i', True), 'grass': (',', 'g', True), 'snow': (']', 's', True), 'moss': (',', 'm', False), 'gravel': ("'", 'g', True), 'tilled_soil': (';', 't', True), 'floor': ('_', 'w', True), 'cobblestone': ('Q', 'c', True), 'stone_floor': ('_', 's', False), 'brick_floor': ('_', 'b', False), 'tile_floor': ('_', 't', False), 'sandstone_floor': ('_', 'd', False), 'straw': ('_', 'x', False), 'ash': ("'", 'a', False), 'carpet': ('_', 'c', False), 'tall_grass': ('"', 'g', True), 'flowers': ('"', 'f', False), 'tree': ('T', 't', True), 'pine': ('T', 'p', False), 'bush': ('"', 'b', False), 'willow': ('T', 'w', False), 'palm': ('T', 'a', False), 'dead_tree': ('T', 'd', False), 'cactus': ('"', 'c', False), 'mushrooms': ('"', 'm', False), 'boulder': ('^', 'b', True), 'stones': ('^', 's', False), 'crops': ('7', 'c', True), 'crop_sprouts': ('7', 's', False), 'stone_wall': ('#', 's', True), 'stone_wall_broken': ('1', 's', True), 'stone_window': ('4', 's', True), 'stained_window': ('4', 'g', False), 'wood_wall': ('#', 'w', False), 'wood_wall_broken': ('1', 'w', False), 'wood_window': ('4', 'w', False), 'rubble': ('^', 'r', False), 'hedge': ('#', 'h', False), 'brick_wall': ('#', 'b', False), 'brick_window': ('4', 'b', False), 'plaster_wall': ('#', 'p', False), 'plaster_window': ('4', 'p', False), 'sandstone_wall': ('#', 'y', False), 'sandstone_window': ('4', 'y', False), 'embers': ('e', 'e', True), 'blood': ('e', 'b', False), 'cliff': ('X', 'c', True), 'rock_wall': ('X', 'r', False), 'door': ('+', 'd', True), 'door_open': ('/', 'd', True), 'door_locked': ('D', 'l', True), 'fence': ('|', 'f', True), 'gate': ('+', 'g', False), 'gate_open': ('/', 'g', False), 'bridge': ('=', 'b', True)}  # terrain id -> (class glyph, sub letter, is class default)
GRIDS = ("base:", "cover:", "features:", "grid:")


def convert(text):
    lines = text.split("\n")
    out, i = [], 0
    while i < len(lines):
        line = lines[i]
        s = line.strip()
        if s.startswith("REGION v1"):
            out.append(line.replace("REGION v1", "REGION v2")); i += 1; continue
        if s in GRIDS:
            rows = lines[i + 1:i + 51]
            n = 0
            while n < len(rows) and rows[n].strip() not in GRIDS + ("entities:", "end") and not rows[n].startswith("```"):
                n += 1
            rows = rows[:n]
            cls_rows, sub_rows, any_sub = [], [], False
            for r in rows:
                c, t = [], []
                for ch in r:
                    tid = V1.get(ch)
                    if tid is None:          # space, entity glyph, unknown: keep
                        c.append(ch); t.append(" "); continue
                    g, sub, dflt = V2[tid]
                    c.append(g)
                    t.append(" " if dflt else sub)
                    any_sub |= not dflt
                cls_rows.append("".join(c)); sub_rows.append("".join(t).rstrip())
            out.append(line); out += cls_rows
            if any_sub and s in ("cover:", "features:"):
                out.append("cover_types:" if s == "cover:" else "feature_types:")
                out += sub_rows
            i += 1 + n
            continue
        out.append(line); i += 1
    return "\n".join(out)


for path in sys.argv[1:]:
    t = open(path).read()
    if "REGION v2" in t:
        print(path, "already v2"); continue
    open(path, "w").write(convert(t))
    print(path, "converted")
