# Edit command language

A line-based command language over the region editing API
(`src/world/region_edit.h`). The level editor's `:` console, the headless
`--apply` mode, and (optionally) the narrative director all use it.

Terrain/entity arguments accept an **id** (`pine`) or a class **glyph** (`T` = the class default, a broad-leaf tree).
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

## Generation tools (intention level)

Built on the primitives above (`src/world/gen_tools.c`); all respect the
placement rules, are deterministic (seed defaults to a hash of the command
text; `seed=N` overrides) and are available in the editor's **Tools** panel
(`T`), which shows the command for every use.

| Command | Effect |
|---|---|
| `field <name> <scale> [octaves=3] [seed=N]` | compute a named Perlin field in [0,1] for later `bands` / `scatter field=` |
| `bands <field> <th>:<terrain\|keep> ... [in=] [on=] [fade=N]` | assign terrain by field value (band i covers values ≤ th); `fade` lowers the field over N tiles towards the edges of the `in=` area, so high bands taper out instead of ending in a straight line |
| `scatter <terrain\|entity> <prob> [in=] [on=] [field=] [spacing=N] [max=N]` | masked scatter; entities too (`scatter deer 0.02 on=grass max=4`) |
| `path <x,y> <x,y> ... [type=dirt\|water\|deep_water\|lava\|none] [width=1] [wobble=0] [clear] [wear] [bank=sand] [bank_width=1] [route]` | roads, trails and **rivers** (choose a water material); meanders by `wobble`; `route` goes around water, walls, hedges and fences, keeping to the straight line where it can; roads never knock down walls, doors, fences or indoor floors (liquids wash things away); no automatic bridges (`connect` adds them where needed) |
| `exits <nsew> [from=x,y] [type=dirt] [width=2] [wobble=2]` | trails from a hub to map edges (they wear the grass so they show) |
| `blob <cx> <cy> <r> <terrain> [jitter=0.3]` | ragged disk |
| `ring <cx> <cy> <r> <terrain> [gaps=0]` | circle outline with gaps |
| `outline <x> <y> <terrain> [inner\|outer]` | outline the contiguous area at (x,y) — a pool (shallow + deep), a field, a room; auto-places outside when the material can't stand on the edge. Outlines never cut a road (cobblestone/gravel): a fence becomes a gate, a wall an open doorway, a hedge or cliff a gap |
| `outline <x0> <y0> <x1> <y1> <terrain>` | outline a rectangle |
| `building <x0> <y0> <x1> <y1> [shape=rect\|L\|T\|U\|cross\|round] [walls=] [floor=] [door=auto\|n\|s\|e\|w\|none] [locked] [windows=N] [window=<type>] [nojoin]` | building on a footprint; walls trace the outline, `auto` door faces open ground / roads, windows on straight runs (`window=stained_window` overrides the type). A wall shared with a neighbouring room gets a door (**join**, unless `nojoin`), so wings built with `door=none` open into the hall. A road that crosses the footprint gets one doorway where it meets each wall (gatehouses). Fails with an explanation if a wall can't stand (e.g. over water) |
| `building rect:x0,y0,x1,y1 [rect:...] [circle:cx,cy,r] ... [options]` | any footprint as a union of rectangles and circles |
| `partition <x0> <y0> <x1> <y1> [walls=] [doors=1]` | interior wall along a line; doors where both sides are open |
| `dress <x0> <y0> <x1> <y1> <entity>[:n][@wall\|@center\|@corner\|@near[:entity]\|@rows\|@any] ...` | place objects by placement hint; `@rows` lines them up on every other row with a centre aisle (pews, beds); never blocks a door, splits the room, or boxes an object in |
| `mirror <x0> <y0> <x1> <y1> [axis=x\|y\|both]` | copy the first half of the area onto the second (all layers + entities) |
| `connect [min=4]` | make every walkable area (≥ min tiles) reachable from the spawn with the cheapest openings: wall→door, fence→gate, hedge/cliff→gap, deep water→bridge, objects moved aside; keeps the ground in front of every door clear (trees and bushes within 2 tiles, blocking objects at the door), including doors it makes itself |
| `ruin <x0> <y0> <x1> <y1> [walls=] [floor=] [decay=0.4]` | broken walls, rubble, gaps |
| `maze <x0> <y0> <x1> <y1> [cell=3] [walls=] [floor=] [braid=0.05] [entrance=auto\|n\|s\|e\|w]` | labyrinth with one entrance placed as far from the central goal as possible |
| `cave <x0> <y0> <x1> <y1> [walls=rock_wall] [floor=stone] [fill=0.45] [steps=4]` | cellular-automata caves, single connected system; the outside of the rock mass is left ragged |

Filters: `in=all|rect:x0,y0,x1,y1|disk:cx,cy,r`, `on=a|b` (tile has one of
these terrains on any layer), `field=name>v|name<v|name:lo..hi`.

Check a result: `build/asciigame --validate --region R.txt` (spawn,
reachability, unreachable entities and areas, blocked door fronts) or the **Validate** tool in the
editor. Ending a script with `connect` guarantees reachability.

There are deliberately **no preset generators** (no fixed floorplans or
furniture sets): structures are composed from footprints, partitions and
dressing lists so the designer — or a model — decides the layout.

## Script language (loops, variables)

Command scripts (`--apply`, `run <file>` in the editor console,
`tools/build_worlds.sh`) support:

```
set n 5                      # variables (numbers)
for i 0 ${n-1} [step]        # inclusive loop, nestable
  place lamp_post ${2 + i*6} 12
end
place statue ${rand(10,20)} 30   # rand(lo,hi): deterministic per script
```

`${expr}` is replaced anywhere in a line; expressions support `+ - * / %`,
parentheses, comparisons, variables and `rand(lo,hi)`. Use loops for rows of
flowers or crops, grids of graves or trees, colonnades and lamp lines (the
selection tool does the same interactively: select a 1-tile-wide line and
Apply with a terrain or entity brush).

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

Spawn rules live in `data/registry/spawns.csv` (also in `--dump-legend`). Each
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
