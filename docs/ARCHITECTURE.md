# Architecture

Research prototype for FDG 2027 (track: *Generative AI and Games*; theme
"Bending, Breaking, Blaming: Negotiations with Games"). An LLM story director
implicitly negotiates between a target narrative arc and emergent player
behaviour by generating and modifying an ASCII game world.

## Central principle: intent vs. realization

The director says **what** it wants; the engine decides **how** that is
realized and whether it is legal. The director never mutates game memory
directly — it produces *proposals* (REGION documents or edit commands) that
the engine parses, validates, repairs, and installs.

```
        ┌──────────── Narrative layer (Programmer 2) ─────────────┐
        │  Director: none | mock | exec (external LLM process)    │
        │  reads DirectorContext ─► returns proposal / commands    │
        └─────▲───────────────────────────────────────┬────────────┘
              │ context (read-only)                    │ proposal
┌─────────────┴──────────────┐          ┌──────────────▼───────────────┐
│ Event log, player history  │          │ Region pipeline (engine)     │
│ Narrative state + tracker  │          │ parse → validate → repair →  │
└─────────────▲──────────────┘          │ install  (+ report to dir.)  │
              │ events                  └──────────────┬───────────────┘
┌─────────────┴────────────────────────────────────────▼───────────────┐
│ Runtime: turn loop, rules, World (regions: terrain + entity layers)  │
└──────────────────────────────▲───────────────────────────────────────┘
                               │ read-only
                     Renderer (SDL2) + input
```

## Decisions so far

| Topic | Decision |
|---|---|
| Language / deps | C11 + SDL2 only. Assets are BMP (loaded by `SDL_LoadBMP`), so no image library. |
| Tileset | Kenney *1-Bit Pack* (CC0), 48×22 cells of 16×16. Symbol set constrained to what it can draw. |
| Symbols | One authoritative registry (`src/world/terrain.def`, `entities.def`). Terrain and entity glyphs both name a **class** (all trees are `T`, all tools `(`); the exact type lives in the entity record or, for terrain, in the region file's type grids (`cover_types:` / `feature_types:`). A terrain class shares one layer and walkability. Terrain and entity glyphs never collide. |
| Layers | Four per tile: **base** (ground: dirt, sand, stone, water, lava, ice — always one), **cover** / upper layer (grass, snow, gravel, moss, tilled soil, wood floor — zero or one), **feature** (tall grass, flowers, trees, bushes, cacti, stones, boulders, walls, doors, bridges — zero or one), and **entities** (sparse list with `key="value"` props). |
| Terrain constraints | Covers declare allowed bases, features allowed surfaces (`allowed_on`). Enforced by the editing API and on load; painting a lower layer replaces it and cascades removal of upper layers that no longer fit. Exported in the legend. |
| Procedural tools | `noise` / `cover_noise` / `feature_noise`: ordered weighted bands; cover/features filled per ground type respecting constraints and keeping unlisted types. Editor panel N with one tab per layer. Same API is open to the director. |
| Ecology | `spawns.def`: creature spawn rules by trophic level (environment + prey requirements in a radius). `populate` runs levels in order so prey spawn before predators. Exported in the legend. |
| Exchange / save format | One plain-text REGION document (`docs/REGION_FORMAT.md`) for saves, hand-authored levels and LLM output. |
| Editing tools | Region editing API (`region_edit.h`) + text command language (`edit_cmd.h`, `docs/EDIT_COMMANDS.md`). The level editor is only a UI over these; the director may use the same tools. |
| LLM boundary | `exec` director: engine writes context to an external command's stdin, reads a proposal from stdout. Language/provider independent; game runs without an API key (`none`/`mock`). |
| Latency | Synchronous pause at region boundaries for now. |
| Visibility | Fog of war with FOV (needed so "encountered" means *seen*). |
| Submission | Full paper (metadata Jan 4 2027, paper Jan 11 2027). |

### Deferred: explicit gameplay verbs / interest categories
A richer verb set (gather, fish, craft, investigate, …) each tagged with an
*interest category* was proposed as a way to make player behaviour legible.
It is **deferred**: the LLM may infer preferences from the raw action trace.
If the raw trace proves uninformative for the director (Programmer 2), adding
categorized verbs and per-category counters is the first fallback lever.

## Responsibilities

| Area | Owner |
|---|---|
| World engine, tile registry, region format, editor, generation tools, overall architecture | Programmer 1 |
| Narrative director, interventions, LLM integration, player modelling | Programmer 2 |
| **Complex structure generation** — site layout reasoning (what goes where and next to what), non-overlapping placement / space claims, find-a-spot queries, access rules (which spaces may connect), relation solvers (asciiStructure-style), grammars for castles, towns, dungeons; iterating on the most interesting options | **Programmer 3** |

Programmer 3's starting point: the discussion of options A–F (space claims,
relation solver, zoning, access graph, plan-first prompting, grammars) recorded
in `docs/STRUCTURE_GENERATION.md`, the asciiStructure repository
(https://github.com/mard3v/asciiStructure), and the existing tools in
`src/world/gen_tools.c` (footprint buildings, partition, dress, connect).

## Source layout and ownership

```
src/core/       util, props tokenizer                         P1
src/world/      terrain.def, entities.def, registry,
                region, region_doc (format), region_edit
                (editing API), edit_cmd (command language)    P1  (API shared with P2)
src/render/     gfx (SDL2 wrapper), map_view                  P1 / P3
src/app/        app state, editor mode, play-test mode        P1
src/main.c      CLI + window loop
tools/          make_assets.py (dev-only asset regeneration)
tests/          headless tests (make test)
data/regions/   hand-authored regions (start.txt)
assets/         tiles.bmp, font.bmp, licence
```

Planned additions (not yet created):

```
src/world/world.*        sparse map of regions keyed by (rx,ry), persistence
src/world/validate.*     edge constraints, connectivity repair, report
src/world/fov.*          field of view / seen masks
src/gen/                 procgen fallback, structure templates, asciiStructure adapter (P3)
src/game/                turn loop, actions, event log (JSONL)
src/narrative/           director.h interface, context + text dump,
                         narrative_state, tracker, director_{none,mock,exec}.c   (P2)
```

## Region generation plan

See `docs/GENERATION_PLAN.md`: (1) iterate on generated regions until they meet
Programmer 1's standard, recording a rubric (`docs/REGION_RUBRIC.md`);
(2) connect a smaller model and search tool configurations / prompts with
Claude as judge; (3) script the main world with the winning tools. Layout
scaffolding is option C (optional dimensions); alternatives T0–T5, including
complete free-form ASCII output, stay open as Phase 2 conditions.

## Roadmap

1. **Level editor + play-test** for the starting region — *done*; iterating
   via playtesting (two terrain layers + noise tool added).
2. World of regions: edge transitions, RegionRequest with edge constraints,
   validation/repair, persistence of generated regions, FOV.
3. Event log (JSONL) + basic interactions (talk, inspect, pick up, open).
4. Director interface, DirectorContext text dump, mock director, intervention
   tracker (placed → encountered → engaged → progressed / missed / ignored).
5. `exec` director hand-off to Programmer 2; evaluation harness.

## How a director can author a region (already possible)

Either emit a full REGION document, or emit edit commands against a base
region and run them through `edit_cmd_exec_script()`; e.g. headlessly:

```
./build/asciigame --region base.txt --apply director_cmds.txt --out new.txt
```

`--dump-legend --json` gives the LLM the symbol table; `--print` gives the
combined ASCII view of a region.
