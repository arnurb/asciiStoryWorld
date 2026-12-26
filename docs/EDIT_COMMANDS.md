# Edit command language

A line-based command language over the region editing API
(`src/world/region_edit.h`). The level editor's `:` console, the headless
`--apply` mode, and (optionally) the narrative director all use it.

Terrain/entity arguments accept a **glyph** (`T`) or an **id** (`tree`).
Lines starting with `#` are comments; markdown fences are skipped.

Terrain commands write the **layer implied by the type**: a base type
(`grass`, `water` …) changes the ground, a feature type (`tree`, `stone_wall`
…) changes the feature layer and leaves the ground alone, and `none` clears
the feature layer. So `rect 0 0 9 9 water` then `line 0 5 9 5 0 bridge` gives a
bridge over water.

| Command | Effect |
|---|---|
| `terrain <x> <y> <terrain>` | set one tile |
| `brush <x> <y> <radius> <terrain>` | square brush, radius 0 = one tile |
| `line <x0> <y0> <x1> <y1> <radius> <terrain>` | line of brush stamps |
| `rect <x0> <y0> <x1> <y1> <terrain>` | filled rectangle (inclusive) |
| `fill <x> <y> <terrain>` | flood fill. Base type: contiguous same base. Feature/`none`: contiguous same feature *and* same base |
| `noise <seed> <scale> <base>:<weight> ... [octaves=N] [persistence=P]` | repaint the **whole base layer** from fractal Perlin noise (see below) |
| `place <entity> <x> <y> [key=value ...]` | place entity (replaces occupant); `type=` picks a specific type; `place @ x y` moves spawn |
| `remove <x> <y>` | remove entity at tile |
| `erase <x> <y> <radius>` | remove all entities in square |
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
* The editor's noise panel (N) shows the equivalent command for every change.

## Example

```
meta name Whispering Meadow
noise 7 16 water:2 sand:1 grass:6 stone:2
rect 30 30 40 36 stone_wall
rect 31 31 39 35 floor
rect 31 31 39 35 none
terrain 35 36 door
place N 24 24 type=elder name="Old Gardener" tag=opp1
prop 24 24 dialogue "The garden is dying...|Will you help?"
```

Headless: `./build/asciigame --region in.txt --apply cmds.txt --out out.txt`
(exit code 2 if any command failed).
