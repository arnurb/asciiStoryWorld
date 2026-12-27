# Example worlds (round 3)

Ten 50×50 regions written as **edit-command scripts** (`*.cmds`) using only
the engine's tools — what a director model would emit. Build with
`sh tools/build_worlds.sh`; explore with `./run.sh --region data/worlds/01_castle.txt`
(P play, T tools, Tab ASCII).

Round 3 changes (from your review): footprints of any shape (L, T, U, cross,
round, unions), interior `partition`s, explicit `dress` lists instead of
furniture presets, `connect` for guaranteed reachability, `rows`, `mirror`,
`edge` (plateau cliffs), hedges, brick/plaster/sandstone walls and floors,
ash/embers/blood, skulls/skeletons/pillars/banners, a real statue, furniture
variants.

| # | World | Notable round-3 elements |
|---|---|---|
| 01 | Ravenhold Castle | round towers on the curtain wall, cross-shaped keep with pillared throne hall + partitions, brick L barracks, plaster chapel, kitchen garden in rows, busy courtyard, `connect` |
| 02 | Ashford | plaster/brick/timber/stone houses, L/T/U/cross/round footprints, varied floors, market stalls, street lamps in rows, sandstone cross temple |
| 03 | The Hollow Crypt | round ossuary, T-shaped pillared shrine, skulls/skeletons/blood, locked cell (intended) |
| 04 | Glowroot Caverns | caves + mine with a partition, miners' bones |
| 05 | The Queen's Garden | hedge parterres with flower rows mirrored across the axis, orchard grid, statue colonnade, organic hedge labyrinth |
| 06 | Greypeak Pass | cliffs ring each elevation tier (`edge`), snow on top, ramps from `connect` and the pass road |
| 07 | Field of Ashen Banners | burned hamlet on ash with embers, skeletons, skulls, blood, banners, graves in a grid |
| 08 | Barleywick | L/T/round cottages in plaster/brick/timber, crops in rows, statue on the green |
| 09 | Saltmere Harbor | round lighthouse, partitioned warehouses, L tavern, brick customs house, dressed quay |
| 10 | Temple of Ixa | mirrored shrines, pillared processional, sandstone labyrinth |

All ten validate (only the dungeon's locked cell is unreachable, by design).

## Earlier self-critique (round 2; most items now addressed)

Fixed during this round (tool bugs found by building the worlds):
* floorplan outer doors could open into an inner wall → doors now chosen after
  construction and only where the inside is open floor;
* storage/tavern furnishing could wall off parts of narrow rooms → `furnish`
  now keeps every room's free floor connected;
* walls were the same value as floors (grey on grey, brown on brown) → walls
  darkened with a lit top edge and a foot shadow; cave rock and cliffs darkened;
* mountains read as contour lines → wider cliff band; the hut landed in the lake.

Still weak (proposed rubric items, see `docs/REGION_RUBRIC.md`):
* **Everything is a rectangle.** Buildings, rooms, fields: no L-shapes, round
  towers, irregular ruins. Castles and cities look schematic.
* **Large flat areas.** Castle courtyard, plaza and fields are big uniform
  surfaces with little to read or do.
* **Missing set dressing.** No carts, hay, market stalls, lamps, banners,
  wells, signposts, tents, boats/ships, training dummies.
* **One wall look per material.** All houses share wood or stone walls; no
  plaster, brick, roofs.
* **Placement is blind.** Scripts place by coordinates; with noise-driven
  terrain (mountain) a building can land in a lake. A placement query is needed.

## Which tools mattered

Most used: `rect`/`clear` (staging), `building`, `floorplan`, `path`,
`scatter` (with `in=`/`on=`), `blob`, `place`. Essential for specific
biomes: `field`+`bands` (mountains), `river`, `maze`, `cave`, `ruin`,
`furnish`. Occasional: `ring`, `frame`, `line` (piers, bridges), `exits`.

Gaps found while scripting:
1. **`find_spot`** — "a W×H area that is dry / flat / near water / far from X"
   (the mountain hut problem). Most important for autonomous use.
2. **Compound / site layout** — place several structures with relationships
   (keep north of the courtyard, gatehouse on the south wall, smithy near the
   gate).
3. **Dungeon rooms + corridors** — `room` (carve + floor + optional walls) and
   `connect A B` (corridor with doors), plus lock/key placement that is
   guaranteed solvable.
4. **Line-up placement** — "statues along both sides of the path", "torches
   every 4 tiles along the wall".
5. **Non-rectangular footprints** and symmetry (formal gardens, round towers).

## Building generation: is an asciiStructure-like system the right next step?

| Approach | Strengths | Weaknesses | Best for |
|---|---|---|---|
| Rectangle `building` + auto door (have) | trivial for a model, always valid | boxy, one room | cottages, huts |
| BSP `floorplan` (have) | many rooms, always connected, instant | office-grid look, rooms have no *purpose* order | warehouses, barracks, generic halls |
| **Constraint-based components (asciiStructure)** | semantic composition: components + spatial relations, solver guarantees a valid layout; the model states *intent* ("gatehouse south of courtyard"), the engine realises it | needs component templates; backtracking cost; its own glyphs (adapter) | castles, temples, monasteries, town districts |
| Mission/room graphs (lock-and-key grammars) | encodes progression (key before lock, boss last) — maps directly to narrative opportunities | needs a spatial embedding step | dungeons, quests |
| Prefab stamping | hand-authored quality | low variety | signature rooms (throne room, shrine) |
| Wave-function collapse | rich local texture from examples | weak global structure | decoration, town fabric |
| Cellular automata (have) | organic caves | no semantics | caves, cliffs, ruins decay |

Recommendation: **yes, adopt the asciiStructure idea — at the site-plan level,
not as raw tile stamping.** A compound command takes components (each realised
by an existing tool: `building`, `floorplan`, `maze`, `cave`, a prefab) and
relations (`north_of`, `adjacent`, `inside`, `connected_by path/door`); a
small solver places footprints, then each tool fills its footprint and
`validate` checks the whole. This is the intent-vs-realisation split the
architecture is built on, and it is far easier for a smaller model than
choosing coordinates. For dungeons, pair it with a mission graph so keys,
locks and the goal are always solvable.
