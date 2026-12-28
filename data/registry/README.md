# Tile and entity registry

These spreadsheets define every terrain type, entity type, visual variant
and creature spawn rule. Edit them in any spreadsheet program or text
editor (keep them as CSV), then run `make`. The build turns them into C
headers (`tools/csv2def.c` → `build/gen/`) and reports mistakes as
`file:line: message`. Run `make check` afterwards for the cross-checks the
engine does at startup (glyph classes, spawn rule names).

Ids are lowercase (`stone_floor`); the C code refers to them as
`TER_STONE_FLOOR` / `ENT_LAMP_POST`. Renaming an id breaks code and region
files that use it, so prefer adding rows.

## terrain.csv

One row per terrain type. **Order matters:** all `base` rows, then `cover`
rows, then `feature` rows. Within a glyph class, the first row is the class
default.

| Column | Meaning |
|---|---|
| `layer` | `base` (the ground; every tile has exactly one), `cover` (lies on the base: grass, snow, floors; zero or one), `feature` (stands on the surface: plants, rocks, walls, doors; zero or one). The *surface* is the cover if present, else the base. |
| `id` | machine name used in commands, region files and code |
| `glyph` | **class** glyph. Types that share a layer and walkability share a glyph (all trees `T`, all floors `_`), so an ASCII map stays truthful about movement. Never a space or backtick, never an entity glyph. New types should join an existing class where one fits; free glyphs are scarce. |
| `sub` | one lowercase letter naming the type within its class (`T` + `p` = pine); stored in region files' `cover_types:` / `feature_types:` grids. Unique within the class. |
| `name` | display name |
| `sheet`, `col`, `row` | sprite: sheet 0 = Kenney 1-bit (`assets/tiles.bmp`), 1 = Kenney Roguelike RPG (`rpg.bmp`), 2 = Kenney Caves (`caves.bmp`), 3 = generated tiles (`gen.bmp`, drawn by `tools/build_sheets.py`) |
| `r`, `g`, `b` | representative colour (ASCII view backgrounds, minimaps) |
| `opaque` | covers only: `yes` = drawn solid (floors), `no` = the base shows through (grass, snow) |
| `allowed_on` | covers: the bases it may lie on. Features: the bases **and** covers it may stand on; both must be listed (a tree lists `dirt grass moss`, so it grows on grassy or mossy dirt, never mossy stone). Space separated; may use group names from `terrain_groups.csv`. Always enforced: nothing is placed where it isn't allowed, and when a lower layer changes, upper layers that no longer fit are removed. Empty for bases. |
| `flags` | space separated: `walk` passable (a tile is passable only if every layer present is, unless a feature has `span`); `opaque` blocks sight; `span` bridges water/lava; `water`, `hazard`, `door` tags for rules and the generator; `scatter` offered by the noise tools and treated as natural (paths and door-front clearing may remove it); `dense` cover drawn thicker away from its edges (the sprite column is density level 0; the next 3 columns are levels 1–3, columns +4..+7 a second mask set) |
| `description` | one sentence, shown in the legend and to the generator |

## terrain_groups.csv

Named sets of bases/covers for `allowed_on` (`land_surface` = every walkable
land surface, including floors). Groups may include other groups.

## entities.csv

| Column | Meaning |
|---|---|
| `id`, `name`, `description` | as above |
| `glyph` | class glyph: every person `N`, every tool `(`; the type is stored in the entity record (`type=fishing_rod`). The first row with a glyph is that glyph's default. The first row must be `player`. |
| `class` | `player`, `npc`, `creature`, `feature` (furniture, props), `item` (can be picked up) |
| `sheet`, `col`, `row` | sprite |
| `blocks` | `yes` = occupies its tile (can't be walked through) |

Per-entity properties (`name`, `dialogue`, `text`, `locked`, `contains`…)
live on entity instances in region files, not here; see
`docs/REGION_FORMAT.md`.

## variants.csv

Extra sprites for a type (`kind` = `terrain` or `entity`). The renderer picks
the base sprite or one of its variants per tile from a hash of the position,
so a forest mixes greens. Purely visual.

## spawns.csv

Creature spawn rules used by `populate`, run by trophic `level` (all level-1
rules first, so prey exists before predators).

| Column | Meaning |
|---|---|
| `entity` | creature id |
| `level` | trophic level |
| `radius` | requirements are counted in the (2·radius+1)² square around a candidate tile |
| `requires` | space-separated conditions, all must hold: `name\|name>=N` at least N matching things, `name<=N` at most N. A name is a terrain id (counted if any layer has it) or an entity id (creatures already spawned or placed); `\|` sums names. |
| `on` | terrain ids it may stand on (`\|` separated, any layer) |
| `chance` | probability per eligible tile (visited in seeded random order) |
| `spacing` | minimum distance to another of the same type |
| `max` | at most this many per region |
