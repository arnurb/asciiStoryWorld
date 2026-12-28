"""Decode a REGION v2 file into per-layer grids of terrain ids (tests only).
   load(path, legend_json_path) -> {"base": [[id..]..], "cover": ..., "feature": ...}
   (None where a layer is empty)."""
import json


def load(path, legend_path):
    terr = json.load(open(legend_path))["terrain"]
    by_class = {(t["glyph"], t["sub"]): t["id"] for t in terr}
    default = {t["glyph"]: t["id"] for t in terr if t["default_for_glyph"]}
    lines = open(path).read().split("\n")

    def grid(name):
        if name + ":" not in lines:
            return [" " * 50] * 50
        i = lines.index(name + ":")
        return [r.ljust(50)[:50] for r in lines[i + 1:i + 51]]

    out = {}
    for layer, g, tg in (("base", "base", None), ("cover", "cover", "cover_types"), ("feature", "features", "feature_types")):
        cls, sub = grid(g), grid(tg) if tg else [" " * 50] * 50
        out[layer] = [[None if cls[y][x] == " " else
                       (by_class[(cls[y][x], sub[y][x])] if sub[y][x] != " " else default[cls[y][x]])
                       for x in range(50)] for y in range(50)]
    return out
