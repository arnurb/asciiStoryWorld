# Example worlds (round 2)

Ten 50×50 regions written as **edit-command scripts** (`*.cmds`) using only
the engine's tools — exactly what a director model would emit. Build them
with `sh tools/build_worlds.sh` (writes `*.txt` + a validation line each);
explore with `./run.sh --region data/worlds/01_castle.txt` (P to play, T for
the Tools panel, Tab for ASCII).

| # | World | Built with | Hooks |
|---|---|---|---|
| 01 | Ravenhold Castle — moat, curtain wall, 4 towers, keep (throne hall + quarters), barracks, smithy, kitchen garden, well | rect, frame, building×7, floorplan, scatter, blob, ring, line, path | king's missing daughter, smith trade, tower ledger |
| 02 | Ashford — walled river city, street grid, gates, bridges, plaza, guildhall, temple, library, tavern | river, path×4, line (bridges), frame + gates, building×9, floorplan×2 | missing charter, river spirit, merchants |
| 03 | The Hollow Crypt — rock-cut dungeon: hall, cells, crypt, library, armoury, flooded room, carpeted shrine | rect (rock), clear+rect rooms, path corridors, building cells, furnish, scatter | locked vault + key, the Hollow King |
| 04 | Glowroot Caverns — CA caves, underground lake, moss/mushroom groves, crystal grotto, mine | cave, blob, cover_noise, scatter, building, path tunnels, populate | singing lake, foreman's log |
| 05 | The Queen's Garden — axial walks, fountain, flower parterres, orchard, glasshouse with crops, labyrinth, pond | path, ring, blob, frame, scatter, building, maze, line | lost shears in the maze |
| 06 | Greypeak Pass — cliff-ringed highlands, snowfields, pine slopes, alpine lake, pass road, hut | field + bands×4, scatter, path (clear), building, populate | wolves, the old mine |
| 07 | Field of Ashen Banners — craters, trench + palisade, ruined fort, burned hamlet, siege camp, field hospital, graves | cover/feature_noise, blob, ring, path, line, ruin×4, building, floorplan, scatter | fallen captain's banner, surgeon's letters |
| 08 | Barleywick — fenced crop fields, orchard, road of cottages (doors face the road), barn, well, pond | path, rect, scatter, frame + gate, building×5, floorplan, blob, ring | gossip, peddler, orchard |
| 09 | Saltmere Harbor — sea (deep/shallow), beach, piers, lighthouse on a point, warehouses, tavern, fish market | rect, blob, line (piers), building, floorplan×2, path, scatter | crewless ship, lamp oil |
| 10 | Temple of Ixa — oasis, statue-lined processional, outer court, side shrines, labyrinth sanctum | bands, blob, scatter (statues in lines), path, frame, building, maze (entrance far from the goal) | missing gem of the sun disc |

All ten validate: spawn reachable, 0 unreachable entities except the locked
dungeon cell (intended).

## Self-critique (judge pass before your review)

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
