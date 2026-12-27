# Edit command language

A line-based command language over the region editing API
(`src/world/region_edit.h`). The level editor's `:` console, the headless
`--apply` mode, and (optionally) the narrative director all use it.

Terrain/entity arguments accept a **glyph** (`T`) or an **id** (`tree`).
Lines starting with `#` are comments; markdown fences are skipped.

Terrain commands write the **layer implied by the type**: base (`dirt`,
`water` …), cover (`grass`, `snow`, `floor` …) or feature (`tree`,
`stone_wall` …). So `rect 0 0 9 9 water` then `line 0 5 9 5 0 bridge` gives a
bridge over water. Use `erase`/`clear` to remove cover, features or entities.

**Constraints and cascade.** Every cover lists the bases it may lie on, every
feature the surfaces (cover, or bare base) it may stand on — `allowed_on` in
the legend; e.g. grass → dirt, cactus → sand, trees → grass/dirt/moss,
bridge → water/lava. They are always enforced:
* covers/features are never placed where they aren't allowed (area commands
  skip those tiles; a command that placed nothing fails, naming what's allowed);
* painting a lower layer always **replaces** it and removes any upper layer
  that no longer fits (sand over grass+tree → bare sand).

| Command | Effect |
|---|---|
| `terrain <x> <y> <terrain>` | set one tile |
| `brush <x> <y> <radius> <terrain>` | square brush, radius 0 = one tile |
| `line <x0> <y0> <x1> <y1> <radius> <terrain>` | line of brush stamps |
| `rect <x0> <y0> <x1> <y1> <terrain>` | filled rectangle (inclusive) |
| `fill <x> <y> <terrain>` | flood fill the contiguous area matching the start tile on the target layer and every layer below it |
| `noise <seed> <scale> <base>:<weight> ... [octaves=N] [persistence=P]` | repaint the **whole base layer** from fractal Perlin noise (see below) |
| `cover_noise <seed> <scale> <cover\|none>:<weight> ... [octaves=N]` | scatter cover from noise, per base, respecting constraints |
| `feature_noise <seed> <scale> <feature\|none>:<weight> ... [octaves=N]` | scatter features from noise, per surface, respecting constraints |
| `populate <seed> [density=F] [only=deer,wolf,...] [keep]` | spawn creatures from the environment by trophic level (see below) |
| `place <entity> <x> <y> [key=value ...]` | place entity (replaces occupant); `type=` picks a specific type; `place @ x y` moves spawn |
| `remove <x> <y>` | remove entity at tile |
| `erase <x> <y> <radius> [layers]` | clear layers in a square; `layers` = comma list of `cover`, `feature`, `entity`, or `all` (default) |
| `clear <x0> <y0> <x1> <y1> [layers]` | same over a rectangle |
| `replace <x0> <y0> <x1> <y1> <from\|any\|none> <to\|none>` | on one layer, turn every `from` in the rectangle into `to` (`any` = every tile, `none` = empty tiles; `to=none` deletes, e.g. `replace 0 0 49 49 tree none`) |
| `move <x0> <y0> <x1> <y1>` | move an entity |
| `prop <x> <y> <key> <value>` | set entity property (`""` clears) |
| `spawn <x> <y>` | set player start |
| `meta <name\|biome\|description> <text...>` | region metadata |

Scripts never stop on the first error: each failing line is reported
(`EditScriptReport`: executed / failed / first error with line number), so a
director can be told exactly which tool calls failed and why.

## Noise

`noise 42 16 water:2 sand:1 grass:6 stone:2 octaves=3`

* Bands are listed from **lowest to highest** noise value — think elevation:
  water, then beaches, then grass, then rock.
* Each weight is that band's **share of the map** (quantile-based: weights
  `1 1` give exactly half each).
* `scale` ≈ blob size in tiles; `octaves` = detail (1 smooth … 8 rough).
* Deterministic for a given seed; features and entities are untouched.
* Cover and features that don't fit the new ground are removed.
* The editor's noise panel (N) shows the equivalent command for every change.

## Cover and feature noise

```
cover_noise 5 12 none:2 grass:8 gravel:1 moss:2
feature_noise 8 8 none:6 tall_grass:2 flowers:1 tree:3 cactus:1 stones:1 boulder:1
```

* Bands are types of that layer or `none` (leave empty), ordered low → high so
  neighbours blend: `none, tall_grass, tree` reads as a clearing thickening
  into forest.
* **Each kind of ground below is filled separately** (cover: per base;
  features: per surface). Only bands allowed there compete and weights are
  shares *of that ground*: above, sand gets none:cactus:stones:boulder =
  6:1:1:1 wherever the sand is.
* Empty tiles and tiles holding any *natural* type of that layer (flag
  `T_SCATTER`) are regenerated — so a type left out of the bands disappears —
  while built things (floors, tilled soil, walls, doors, bridges) survive.
* Typical workflow: `noise` (ground) → `cover_noise` → `feature_noise`.

## Creatures (`populate`)

Spawn rules live in `src/world/spawns.def` (also in `--dump-legend`). Each
rule gives a trophic level, a radius, requirements counted in the square
around a candidate tile, the terrain the creature may stand on, a chance,
a minimum spacing and a per-region maximum, e.g.

```
deer  L1 r6   grass|tall_grass>=14 tree|pine|bush>=3 water>=1
wolf  L2 r10  deer>=2 tree|pine>=6
bear  L3 r12  deer|wolf>=2 bush>=2 tree|pine>=10
```

* Levels run in order (all L1, then L2, ...), so predators only appear where
  their prey already spawned. Requirements can name terrain (any layer) or
  creatures; `|` sums names; `<=N` expresses avoidance (`lava<=0`).
* `density` scales every chance; `only=` restricts to some creatures; by
  default every rule-governed creature is removed first (re-roll), `keep`
  adds to what's there. Creatures without rules, NPCs and items are untouched.
* Deterministic for a seed. Editor: noise panel → Creatures tab.

## Example

```
meta name Whispering Meadow
noise 7 16 water:2 sand:1 dirt:7 stone:2
cover_noise 5 12 none:2 grass:8 moss:2
feature_noise 8 8 none:6 tall_grass:2 tree:3 cactus:1
rect 30 30 40 36 dirt
rect 30 30 40 36 stone_wall
rect 31 31 39 35 floor
clear 31 31 39 35 feature
terrain 35 36 door
place N 24 24 type=elder name="Old Gardener" tag=opp1
prop 24 24 dialogue "The garden is dying...|Will you help?"
```

Headless: `./build/asciigame --region in.txt --apply cmds.txt --out out.txt`
(exit code 2 if any command failed).
