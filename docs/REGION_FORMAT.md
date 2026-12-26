# REGION document format (v1)

Plain text, one format for save files, hand-authored levels and director/LLM
output. Parsed by `region_doc_parse()` (`src/world/region_doc.c`).

Each tile has three layers:

| Layer | Contents | Per tile |
|---|---|---|
| **base** | ground: dirt, sand, stone, water, lava, ice, wood floor | exactly one |
| **feature** | things on/growing from/built on the ground: grass, trees, flowers, moss, boulders, snow, walls, doors, bridges … | zero or one, and only on bases it allows (`allowed_on`) |
| **entity** | NPCs, creatures, interactive objects, items | sparse list |

A tile is walkable if its base is walkable and its feature (if any) is
walkable — or if the feature spans water (bridge).

```
REGION v1
name: Whispering Meadow
biome: meadow
description: A sunlit field humming with bees.
ground: dirt             # optional: base used under feature/entity glyphs in a combined grid
spawn: 25 20             # player start (x y), optional
base:
..................................................   <- 50 lines of 50 base glyphs ('.' = dirt)
...
features:
,,,,,TT,,**,,,                                       <- 50 lines; space = no feature (',' = grass)
...
entities:
N 24 24 type=villager name="Old Gardener" dialogue="The garden is dying...|Will you help?" tag="opp1"
( 10 12 type=fishing_rod
end
```

## Grid sections

* `base:` — 50 rows of base glyphs.
* `features:` — 50 rows of feature glyphs; space (or a short row) = no feature.
* `grid:` — a **single combined grid** (what `--print` shows). Every glyph is
  routed to its layer: base glyphs set the base, feature glyphs set the feature
  on top of `ground`, entity glyphs create a default entity on `ground`, `@`
  sets the spawn. This is the easiest form for an LLM to produce.

Saved files always use `base:` + `features:` + an explicit entity list, so
save/load is lossless.

## Rules

* Coordinates: `x` = column 0..49 (left→right), `y` = row 0..49 (top→bottom).
* Glyphs come from the shared legend (`./build/asciigame --dump-legend`).
  No glyph is ever a backtick, so grids are safe inside markdown code fences.
* **Entity lines**: `<class glyph> <x> <y> [type=<id>] [key=value ...]`.
  `type=` selects the specific type (e.g. `type=merchant` for glyph `N`);
  without it the default type for that glyph is used. Other `key=value` pairs
  are entity properties. Values may be quoted; `\"` and `\\` are the only escapes.
* Features on a base they don't allow are removed on load (counted in
  `RegionDocReport.invalid_features`).
* Lenient parsing (for LLM output): markdown code fences and text before the
  header are ignored; short/missing rows are padded; unknown glyphs become
  `ground`; unknown header keys are ignored. Problems are counted in a
  `RegionDocReport` rather than failing.
* Property conventions (not enforced yet): `name`, `dialogue` (lines separated
  by `|`), `tag` (narrative intervention id), `contains`, `locked`, `text`.
