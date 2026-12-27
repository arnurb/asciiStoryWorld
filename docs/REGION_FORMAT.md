# REGION document format (v1)

Plain text, one format for save files, hand-authored levels and director/LLM
output. Parsed by `region_doc_parse()` (`src/world/region_doc.c`).

Each tile has four layers:

| Layer | Contents | Per tile |
|---|---|---|
| **base** | ground: dirt, sand, stone, water, lava, ice | exactly one |
| **cover** ("upper") | lies directly on the base: grass, snow, gravel, moss, tilled soil, wood floor, cobblestone | zero or one, only on bases it allows |
| **feature** | stands on the *surface* (cover if present, else base): tall grass, flowers, trees, bushes, cacti, stones, boulders, walls, doors, fences, gates, bridges | zero or one, only on surfaces it allows |
| **entity** | NPCs, creatures, interactive objects, items | sparse list |

`allowed_on` for each cover/feature is in the legend. A tile is walkable if
every layer present is walkable (or a feature spans it, e.g. a bridge over
lava). Water, trees and boulders can be walked through; lava, walls, fences,
locked doors and closed doors/gates block (closed doors and gates open when
the player walks into them). Cover is drawn either transparent (grass,
snow, gravel, moss, tilled soil: the base shows through) or opaque (floors).

```
REGION v1
name: Whispering Meadow
biome: meadow
description: A sunlit field humming with bees.
ground: dirt             # optional: base used under cover/feature/entity glyphs in a combined grid
ground_cover: grass      # optional: cover put under feature/entity glyphs in a combined grid
spawn: 25 20             # player start (x y), optional
base:
..................................................   <- 50 lines of 50 base glyphs ('.' = dirt)
...
cover:
,,,,,,,,,,,,,,,                                       <- 50 lines; space = no cover (',' = grass)
features:
     TT  **                                           <- 50 lines; space = no feature
...
entities:
N 24 24 type=villager name="Old Gardener" dialogue="The garden is dying...|Will you help?" tag="opp1"
( 10 12 type=fishing_rod
end
```

## Grid sections

* `base:` — 50 rows of base glyphs.
* `cover:` — 50 rows of cover glyphs; space (or a short row) = no cover.
* `features:` — 50 rows of feature glyphs; space (or a short row) = no feature.
* `grid:` — a **single combined grid** (what `--print` shows: top-most layer
  per tile). Every glyph is routed to its layer: base glyphs set the base;
  cover glyphs set the cover on `ground`; feature and entity glyphs go on
  `ground` + `ground_cover`; `@` sets the spawn. Easiest form for an LLM.

Saved files always use `base:` + `cover:` + `features:` + an explicit entity
list, so save/load is lossless.

## Rules

* Coordinates: `x` = column 0..49 (left→right), `y` = row 0..49 (top→bottom).
* Glyphs come from the shared legend (`./build/asciigame --dump-legend`).
  No glyph is ever a backtick, so grids are safe inside markdown code fences.
* **Entity lines**: `<class glyph> <x> <y> [type=<id>] [key=value ...]`.
  `type=` selects the specific type (e.g. `type=merchant` for glyph `N`);
  without it the default type for that glyph is used. Other `key=value` pairs
  are entity properties. Values may be quoted; `\"` and `\\` are the only escapes.
* Covers/features on ground they don't allow are removed on load (counted in
  `RegionDocReport.invalid_features`).
* Lenient parsing (for LLM output): markdown code fences and text before the
  header are ignored; short/missing rows are padded; unknown glyphs become
  `ground`; unknown header keys are ignored. Problems are counted in a
  `RegionDocReport` rather than failing.
* Property conventions (not enforced yet): `name`, `dialogue` (lines separated
  by `|`), `tag` (narrative intervention id), `contains`, `locked`, `text`.
