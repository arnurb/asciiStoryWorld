# REGION document format (v1)

Plain text, one format for save files, hand-authored levels and director/LLM
output. Parsed by `region_doc_parse()` (`src/world/region_doc.c`).

```
REGION v1
name: Whispering Meadow
biome: meadow
description: A sunlit field humming with bees.
ground: grass            # optional: terrain under entity glyphs found in the grid
spawn: 25 20             # player start (x y), optional
grid:
..................................................   <- 50 lines of 50 chars
...
entities:
N 24 24 type=villager name="Old Gardener" dialogue="The garden is dying...|Will you help?" tag="opp1"
( 10 12 type=fishing_rod
C 38 34 type=chest contains="seed,key" locked="yes"
end
```

## Rules

* Coordinates: `x` = column 0..49 (left→right), `y` = row 0..49 (top→bottom).
* **Grid** characters are terrain glyphs from the legend
  (`./build/asciigame --dump-legend`). Saved files always contain a
  terrain-only grid.
* **Entity glyphs inside the grid are accepted** (convenient for LLM output):
  the tile becomes `ground` terrain and a default-type entity is created there.
  `@` in the grid sets the spawn point.
* **Entity lines**: `<class glyph> <x> <y> [type=<id>] [key=value ...]`.
  `type=` selects the specific type (e.g. `type=merchant` for glyph `N`);
  without it the default type for that glyph is used. All other `key=value`
  pairs are stored as entity properties. Values may be quoted; `\"` and `\\`
  are the only escapes.
* Lenient parsing (for LLM output): markdown code fences (```) and text before
  `REGION`/`grid:` are ignored; short or missing grid rows are padded with
  `ground`; unknown glyphs become `ground`; unknown header keys are ignored.
  Problems are counted in a `RegionDocReport` rather than failing.
* Property conventions (not enforced yet): `name`, `dialogue` (lines separated
  by `|`), `tag` (narrative intervention id), `contains`, `locked`, `text`.
