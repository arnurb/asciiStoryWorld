# Region rubric (Programmer 1's standard of interest)

Built up during Phase 1 of `docs/GENERATION_PLAN.md`; used by the judge in
Phase 2. Entries are recorded at two levels:

* **Principle** — the underlying intent behind a critique (*why* it matters:
  player experience, informative traces, narrative usefulness, coherence).
  The judge applies principles to situations no critique anticipated.
* **Criterion** — a concrete, checkable instance of a principle (ideally
  measurable by `validate` or the variety metrics).

The rubric is a floor, not a ceiling: the judge may reject a region for a
reason not listed, stating the inferred principle. Such reasons are added
under *Proposed* until Programmer 1 confirms or overrules them.

## Principles

* **P1 Legible at a glance.** Every kind of thing should read differently from
  its neighbours — walls vs floors, deep vs shallow water, rock vs cave floor.
  (From: tile critiques; walls same value as floors.)
* **P2 Places look made or grown, not generated.** Ruins look collapsed,
  vegetation thickens naturally, materials vary slightly; avoid neat,
  stamped repetition. (From: "ruins look too neat", grass sparse, tree colours,
  slight hue variety, buildings similar and boring.)
* **P3 Structures make physical sense.** Doors face somewhere you can walk
  from; buildings don't stand in lakes; rooms connect. (From: door facing
  the neighbouring wall.)
* **P4 Challenge is real.** A labyrinth must make you work for its centre; an
  obstacle must not be trivially bypassed. (From: labyrinth with a direct path.)
* **P6 Tools must not narrow the design space.** Prefer composable
  primitives over preset generators; variety comes from composition. (From:
  doubts about floorplan and furnish presets.)
* **P7 Every place is reachable as intended.** Rooms, fields and courtyards
  connect; objects never block a door; locks are deliberate. (From: castle
  towers open to the moat, blocked throne-room door, unreachable farm.)
* **P5 Terrain tells you what it is.** A canyon has cliffs, not brick walls;
  farms have crops; snow looks like snow. (From: cliff and snow critiques.)

## Criteria

| Id | Criterion | Principle | Check (auto / judge) |
|---|---|---|---|
| C1 | Spawn passable; every entity reachable unless deliberately locked | P3 | auto: `--validate` |
| C2 | Every door has open, walkable ground on both sides and does not face a wall within 2 tiles | P3 | auto (test) + judge |
| C3 | A maze/labyrinth goal is ≥ N steps from its single entrance; no bypass around it | P4 | auto (partially) |
| C4 | Walls are visually distinct from the floor beside them | P1 | judge |
| C5 | No structure overlaps water/lava/cliffs unless it is meant to (bridge, pier) | P3 | auto: building fails if a wall can't stand |
| C6 | No unreachable walkable area ≥ 4 tiles (except behind deliberate locks) | P7 | auto: `--validate` areas; `connect` |
| C7 | Buildings vary in footprint and material; no settlement made only of rectangles of one material | P2 | judge |
| C8 | Symmetric compositions where the place calls for it (formal gardens, temples) | P2 | judge |
| C9 | Elevation reads as enclosed higher ground (rims around plateaus), not thin walls | P5 | judge |

## Proposed (awaiting confirmation)

| Date | Raised by | Principle inferred | Example region | Status |
|---|---|---|---|---|
| 2026-12-27 | judge | Avoid all-rectangle composition; vary footprints (P2) | castle, city | proposed |
| 2026-12-27 | judge | Large flat areas need detail or purpose (P2) | castle courtyard, fields | proposed |
| 2026-12-27 | judge | Placement must respect generated terrain (P3) — needs a find-spot tool | mountain hut in lake | proposed |
| 2026-12-27 | judge | Settlements need set dressing (carts, stalls, lamps, wells) (P2) | city, village, harbor | proposed |

## Decision log

| Date | Region | Verdict | Programmer 1's critique | Principle → criterion |
|---|---|---|---|---|
| 2026-12-27 | round 1, all | revise | ruins too neat; flowers one huge flower; grass too sparse; sand blobs; one water depth; trees one colour; buildings similar/boring; no crops; brick walls used as cliffs; snow tile poor | P1, P2, P5 → new tileset, generated tiles, variants, jitter, density |
| 2026-12-27 | 01 crossroads | revise | door faces the wall of the next house | P3 → C2 |
| 2026-12-27 | 08 labyrinth | revise | no complex path: walk straight to the entrance | P4 → C3 |
| 2026-12-27 | tools | — | floorplan and furnish presets may constrain designs | P6 → removed; compositional tools |
| 2026-12-27 | 01 castle (r2) | revise | corner rooms open onto the moat; items block the throne-room door; farm unreachable | P3, P7 → C5, C6, connect |
| 2026-12-27 | 02 city (r2) | good, revise | rooms look alike: need wall/floor materials and decoration | P2 → C7, new materials, dress |
| 2026-12-27 | 04 caves, 05 garden (r2) | good | garden: add impassable hedge, symmetry, rows of flowers | P2 → C8, hedge, mirror, rows |
| 2026-12-27 | 06 mountain (r2) | revise | cliffs form thin walls instead of enclosing higher ground | P5 → C9, edge tool |
| 2026-12-27 | 07 battlefield (r2) | revise | missing skulls, skeletons, blood, embers/charcoal | P5 → new decals |
| 2026-12-27 | 08 village (r2) | good, revise | non-square homes; a proper statue | P2 → C7, shapes, statue |
| 2026-12-27 | tools | revise | bands limited to a few entries | → any number of bands |
| 2026-12-27 | all (r2) | revise | structures not complex enough, similar rectangles, similar interiors | P2, P6 → shapes, partition, dress, materials |
| 2026-12-27 | 01 castle (r3) | revise | rooms overlap (farm takes the throne-room wall); throne room shouldn't connect to the farm | P3, P7 → structure layout handed to Programmer 3 |
| 2026-12-27 | 08 village (r3) | good, revise | rooms more interesting but some empty | P2 → dress every interior; dress reports shortfalls |
| 2026-12-27 | tools (r3) | revise | outline fails on pools; boulder sprite is a stump; mountains: use a high band as cliff masses; drop rows (selection line), frame (outline), edge; river = path with water; no automatic bridges; add footprint unions in the editor; scripting with loops; more outdoor set dressing | → implemented in round 4 |
| 2026-12-27 | round 4, all | good, revise | market, desert, swamp, farm, palace: good overall. Problems: trees in front of fishing-hut doors; snake sprite clipped; altar not a flat stone; monastery not identifiable (missing props); swamp dirt too light; one kind of tree; no livestock; chapel benches scattered; Deepdelve stones drawn as wooden props; palace throne room has no doors to its wings; gatehouse can't be walked through; drive to the castle forced through the fountain by hedge corners | P3, P5, P7 → door fronts kept clear (`connect`, `validate`); new sprites (snake, altar, stones); stained glass, monk, bell, lectern, brazier; mud base, willow, palm; cow/sheep/pig/chicken/horse; `dress @rows`; building `join`; doorways where a road crosses a building; `path route`; outline leaves gates/gaps across roads |
| 2026-12-27 | tools (r4) | — | no more hand authoring of complex structures; examples should show how a smaller model would use the tools | P6 → round 5 regions are short tool-only scripts; cities/castles wait for the structure generator (Programmer 3) |
