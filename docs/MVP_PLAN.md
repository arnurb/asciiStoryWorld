# MVP plan

What is left to build, by priority. No owners are assigned here; tasks are
meant to be picked up and split. Deadlines: FDG 2027 metadata 2027-01-04,
full paper 2027-01-11.

**The MVP loop:** the player explores a region and acts (fish, fight, talk,
gather, plant…); actions are logged. When the player walks through a map
edge, the narrative generator receives the story structure, the action log
and the current location's edge information, decides how the story should
continue, and builds the next region with the tools. The engine validates,
repairs and installs it, and the story state is updated.

Priorities:

* **P0 — required for the MVP.** Without it the loop doesn't run or can't be evaluated.
* **P1 — strongly wanted.** Improves quality or the paper; do after P0 works end to end.
* **P2 — optional.** Only if time allows or the P0 results call for it.

## P0 — required

| # | Task | Notes | Depends on |
|---|---|---|---|
| 1 | **Interactions** | Dialogue (talk to NPCs), combat (bump to attack, HP, death/defeat), fishing (rod + water), gathering (berries, mushrooms, stones, wood), planting (seed on tilled soil, watering, growth), pick up / inventory, inspect (notes, signs, graves), open / unlock (keys, chests, locked doors). Each interaction is data-driven where possible (which entity/terrain enables it, what it yields). | — |
| 2 | **Action log** | Every interaction and region transition logged as structured events (JSONL), with turn, position, region, target ids and props (`name`, `tag`). This is the "trace" given to the generator and used in evaluation. | 1 |
| 3 | **Story structure storage** | A file/struct holding the 3-stage arc (call to action, climax, conclusion): the current stage, the story concept, open threads, and the conditions that advance it. Read and written by the generator; saved with the game. | — |
| 4 | **Narrative state tracking + conditions** | Conditions the generator can create and the engine can check against the log and world ("talked to `tag=elder`", "holds `key`", "entered region X", "defeated N wolves"). When conditions are met, the stage advances or a thread closes. | 2, 3 |
| 5 | **Edge transition → generator call** | Walking through a map edge pauses the game, builds a request (story structure, action log since the last call, current region summary, **edge constraints**: roads, rivers, walls, terrain along the shared edge), calls the generator, installs the result and places the player on the matching edge. Visited regions are kept and reloaded. | 2, 3, 6 |
| 6 | **World of regions** | Regions keyed by (rx, ry); persistence; edge continuity (a road leaving east enters the next region's west edge at the same y). | — |
| 7 | **Generation pipeline** | Generator output (command script using the existing tools, or a REGION file) → parse → validate → repair (`connect`, edge continuity, overlap check) → install, with a report the generator can read on failure (retry once). | 6, 9 |
| 8 | **Choose the smaller model** | Local, open-source model and runtime (e.g. via llama.cpp / Ollama) that can follow the tool language; called through the existing `exec` boundary (stdin context → stdout proposal). Decide size vs. speed on the target machine. | — |
| 9 | **Overlap handling (minimum)** | At least a claim map so structures placed by a script can't overlap or overwrite each other (fences eaten by later rects, buildings in lakes); report the conflict back to the generator. | — |
| 10 | **Story concept logging** | Before building, the model writes a short story concept (what it intends for this region and why, given the trace). Stored with the story structure and logged, so intentions can be compared with outcomes. | 3, 8 |
| 11 | **Evaluation** | Study design and measures (arc completion, how the story followed player behaviour, coherence, player experience), logging needed for them, a baseline condition, playtest protocol, analysis. | 2, 4, 10 |

## P1 — strongly wanted

| # | Task | Notes |
|---|---|---|
| 12 | **Train / tune the smaller model** | Use the existing plan (`docs/GENERATION_PLAN.md`): Claude as judge over the region rubric, prompt and tool-subset search, possibly fine-tuning on accepted examples (`data/worlds/` are the first examples). |
| 13 | **Tracking of tried stories** | Record story concepts and how they ended (completed, abandoned, ignored by the player), so the generator doesn't repeat failed approaches and can vary its strategy. |
| 14 | **Constraint solver for structures** | Site layout with relations (next to, inside, facing, reachable from), as in the asciiStructure repository: the generator states intent, the solver finds positions. Replaces hand-placed coordinates for complex buildings and towns. |
| 15 | **Field of view / fog of war** | So "encountered" means *seen*; feeds better conditions ("saw the wolf den"). |

## P2 — optional

| # | Task | Notes |
|---|---|---|
| 16 | **Higher-level player modelling** | Interest categories / play-style estimates derived from the action log, if the raw trace isn't informative enough for the generator. |
| 17 | **Edits to the current region** | Let the generator change things out of the player's sight, not only at edges. |
| 18 | **Richer creature behaviour** | Wandering, fleeing, herding, day/night. |
| 19 | **Tool-condition study** | Compare tool subsets / free-form ASCII output (conditions T0–T5 in `docs/GENERATION_PLAN.md`). |

## Open decisions (needed to split the P0 work)

1. **Action log schema**: event names and fields (blocks 2, 4, 11).
2. **Story structure format**: what a stage, thread and condition look like (blocks 3, 4, 10).
3. **Model and runtime** (blocks 8 and the prompt work).
4. **Generator output**: command script only, or REGION file allowed too.
5. **Dialogue**: scripted lines in props, generated at region creation, or generated live on talk.
6. **Baseline for evaluation**: no generator (random/procedural regions), or the generator without the action log.

## Already in place

Region format (class glyphs, lossless saves), tile and entity registry,
level editor with tools panel, command language with loops, generation
tools (fields/bands, scatter, paths with routing, buildings with joins and
road doorways, dress, partition, maze, cave, ruin, outline), validation and
`connect`, play-test movement and doors, ten example regions, the starting
area (`data/regions/start.cmds`).
