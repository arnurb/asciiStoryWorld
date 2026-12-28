# Architecture

Research prototype for FDG 2027 (track: *Generative AI and Games*; theme
"Bending, Breaking, Blaming: Negotiations with Games"). An LLM narrative
generator implicitly negotiates between a target story arc and what the
player actually does, by generating the next regions of an ASCII world.
What is left to build: [`MVP_PLAN.md`](MVP_PLAN.md).

## Central principle: intent vs. realization

The generator says **what** it wants; the engine decides **how** that is
realized and whether it is legal. The generator never changes game memory
directly. It produces *proposals* (command scripts using the generation
tools, or REGION files) that the engine parses, validates, repairs and
installs, and it gets a report back.

```
        ┌────────────────── Narrative generator (LLM) ─────────────────┐
        │ reads: story structure, action log, current region + edges   │
        │ writes: story concept, next-region proposal (commands)       │
        └──────▲────────────────────────────────────────┬──────────────┘
               │ context (read-only)                     │ proposal
┌──────────────┴───────────────┐          ┌──────────────▼───────────────┐
│ Action log, story state,     │          │ Region pipeline (engine)     │
│ narrative conditions         │          │ parse → validate → repair →  │
└──────────────▲───────────────┘          │ install (+ report)           │
               │ events                   └──────────────┬───────────────┘
┌──────────────┴─────────────────────────────────────────▼──────────────┐
│ Runtime: turn loop, interactions, world of regions (terrain + entities)│
└───────────────────────────────▲───────────────────────────────────────┘
                                │ read-only
                      Renderer (SDL2) + input
```

## Decisions so far

| Topic | Decision |
|---|---|
| Language / deps | C11 + SDL2 only. Assets are BMP (`SDL_LoadBMP`). Python 3 + Pillow only for regenerating sprite sheets. |
| Registry | Every terrain type, entity type, sprite variant and spawn rule is a row in a CSV file in `data/registry/` (see its README). `make` turns them into C headers with `tools/csv2def.c`, checking them. |
| Symbols | Glyphs name a **class**: terrain types that share a layer and walkability share a glyph (all trees `T`), and so do entity types (all tools `(`). The exact type is stored in the entity record, or for terrain in the region file's `cover_types:` / `feature_types:` grids. Terrain and entity glyphs never collide. |
| Layers | Four per tile: **base** (ground; exactly one), **cover** (lies on the base: grass, snow, floors; zero or one), **feature** (stands on the surface: plants, rocks, walls, doors; zero or one), **entities** (sparse list with `key="value"` properties). |
| Placement rules | `allowed_on` per type, enforced by every editing call and on load; changing a lower layer removes upper layers that no longer fit. |
| Generation tools | Intention-level tools (fields/bands, scatter, paths with routing, shapes, buildings, dress, maze, cave, ruin, connect, validate) over the editing API, exposed as a text command language with loops. The editor's Tools panel builds the same commands. No fixed presets: designs are composed. |
| Exchange / save format | One plain-text REGION document (`REGION_FORMAT.md`) for saves, hand-made levels and generator output. |
| LLM boundary | External process (`exec`): the engine writes context to stdin and reads a proposal from stdout. Provider independent; the game runs without a model. |
| Latency | Synchronous pause while a region is generated. |
| Visibility | Field of view / fog of war (planned) so "encountered" means *seen*. |
| Player modelling | Deferred: the generator reads the raw action log. Interest categories are the fallback if the log isn't informative enough. |

## Source layout

```
src/
  core/      util (strings, rng), props (key="value" lists), noise (Perlin)
  world/     registry      symbol meanings (from data/registry/*.csv)
             region        a 50×50 region: base/cover/feature grids + entities
             region_doc    REGION file read/write
             region_edit   the editing API (all placement rules enforced here)
             ecology       creature spawning by trophic level
  gen/       generation tools, one file per family:
             fields, paths, shapes, buildings, dress, areas, connect
  cmd/       the command language: edit_cmds / gen_cmds (one handler per
             command, in tables), args (option parsing), exec (dispatch,
             help), script (set, for/end, ${expr})
  render/    gfx (SDL2 wrapper), map_view (tiles / ASCII drawing)
  app/       editor, editor_tools (Tools panel), editor_noise (noise panel),
             play (play-test), app.h
  main.c     command-line interface and window loop

data/
  registry/  terrain, entity, variant and spawn CSVs (+ README)
  regions/   start.cmds → start.txt, the starting area (default region)
  worlds/    example regions as command scripts (+ built .txt)
  archive/   old outputs kept for reference
tools/       csv2def (registry → C), sprite sheet scripts, world builders (+ README)
tests/       run_tests.sh (headless), fixtures
docs/        this file, MVP plan, formats, commands, generation plan, rubric
assets/      sprite sheets and font (Kenney CC0)
build/       compiled objects, generated headers (build/gen), the binary
```

Planned for the MVP (see `MVP_PLAN.md`):

```
src/game/       turn loop, interactions (talk, fight, fish, gather, plant…),
                inventory, action log (JSONL)
src/world/      world of regions (grid of regions, edge constraints, persistence)
src/narrative/  story structure + state, conditions, generator bridge
                (request/proposal over exec), story concept log
```

## Where do I add…

| I want to add… | Do this |
|---|---|
| a terrain type, entity type, sprite variant or spawn rule | add a row to the CSV in `data/registry/`, run `make` and `make check` |
| a generated sprite | draw it in `tools/build_sheets.py`, run it, reference `sheet 3` in the CSV |
| an editing or generation command | a `static bool cmd_name(CMD_PARAMS)` handler + one table row in `src/cmd/edit_cmds.c` or `gen_cmds.c`; document it in `EDIT_COMMANDS.md` |
| a generation tool | a function in the matching `src/gen/*.c` file, declared in `src/gen/gen.h`, then a command for it |
| an editor Tools-panel entry | a row in the `TOOLS` table in `src/app/editor_tools.c` (it builds the command text) |
| an example region | a `.cmds` script in `data/worlds/`, then `sh tools/build_worlds.sh` |
| a test | a case in `tests/run_tests.sh` (headless: build a region with `--apply`, check with `--validate` / `--print`) |

## Conventions

* `make` builds with `-Wall -Wextra -Wpedantic`; keep it warning-free.
  `make test` must pass before committing.
* Tools are deterministic: randomness comes from a seed (default: a hash of
  the command text; `seed=N` overrides).
* Region files are regenerated from their `.cmds` scripts rather than edited
  by hand; commit both.
* Edit the CSVs, not `build/gen/*`.

## Generating regions with a model

See `GENERATION_PLAN.md`: iterate on generated regions against the rubric
(`REGION_RUBRIC.md`), then a smaller model with Claude as judge, then script
the main world. A model can already author a region by writing a command
script and running it headlessly:

```
./build/asciigame --region base.txt --apply script.cmds --out new.txt
./build/asciigame --commands          # every command with its usage line
./build/asciigame --dump-legend --json  # the symbol table
```
