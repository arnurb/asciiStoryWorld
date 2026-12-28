# Region generation plan

How we get from hand-designed example worlds to autonomous region generation
by a smaller model during play. Agreed 2026-12-27.

## Phase 1 — Reach the standard (human-in-the-loop)

The reviewer and Claude iterate on generated regions (`tools/worlds/`) until
they meet the reviewer's standard of interest.

* Every accept/reject decision is recorded with its reason in
  `docs/REGION_RUBRIC.md`, turning the standard into explicit criteria
  (e.g. "≥3 distinct points of interest", "a meaningful route choice",
  "no uniform noise"). The rubric is the contract for Phase 2.
* The generation primitives used are catalogued (`data/worlds/README.md`) and
  promoted into engine tools as needed.

## Phase 2 — Tool search with a smaller model (Claude as judge)

1. Connect a lower-capability model to the engine through the director
   interface (`exec` boundary), with a fixed evaluation set of prompts/seeds
   (narrative intents, neighbouring terrain, player-history snippets).
2. Give it a **tool configuration** and a **prompt variant**; it generates regions.
3. **Judge**: Claude scores each region against the rubric **and its own
   judgment of the reviewer's intent**, combined with automatic measures (`validate`: placement rules, reachability, lock/key
   deadlocks; variety metrics: terrain entropy, openness, chokepoints, dead
   ends, distance of points of interest, similarity to previous regions).
4. Systematically introduce / swap tool options and prompts until the model
   passes the rubric. Record every configuration and result (this table is a
   paper result: expressive range vs. tool authority).
5. **Calibration**: the reviewer blind-scores a sample before the judge is
   trusted, and spot-checks during the search.
6. **Judge agency**: the rubric is a floor, not a ceiling. The smaller model
   will fail in ways the reference layouts never did (valid but incoherent,
   repetitive, illogical placements, narratively unhelpful, ...). The judge
   reasons from the *principles* behind the reviewer's critiques, not only
   the literal criteria, and may reject a region for an unlisted reason. Each
   such verdict states the inferred principle, is logged as a **proposed**
   criterion, and is confirmed or overruled by the reviewer at the next
   review; confirmed ones join the rubric.
   Known risk: judge self-preference for Claude-like layouts; mitigated by the
   explicit rubric + automatic metrics + human spot checks.

## Phase 3 — Build the main world with the winning tools

The main starting world is written as a script using the tool set that passed
Phase 2 — both as content and as a worked example for the narrative generator.

## Decision: layout scaffolding (option C, current choice)

Layout is described by **optional dimensions**, not a forced template:
connectivity (hub / linear / network / mesh / maze), barriers (none / line /
ring / patches / bands), crossings (many / few / one / hidden), density
(open / mixed / dense), focus (single / several / none), edge exits. A skeleton
generator turns chosen values into anchor points and masks; composite tools
fill them. The ten example worlds are kept as presets / few-shot examples,
not a menu. If no dimensions are given, nothing is imposed.

### Alternatives kept open (candidate tool conditions for Phase 2)

| Id | Tool authority | Notes |
|---|---|---|
| T0 | Primitive edit commands only (`terrain`, `rect`, `line`, `noise`, `place` …) | today's command language |
| T1 | + composite tools (`river`, `path`, `blob`, `building`, `ruin`, `maze`, `field`, `bridge…until land`, `exits`, masked `scatter`) | intention-level, few parameters |
| T2 | + layout dimensions (option C) | current choice |
| T3 | + named layout templates (option A/B) | most scaffolded |
| T4 | Examples only (option D): composites + few-shot example scripts, no layout step | most freedom with tools |
| T5 | **Complete free-form**: the model outputs the whole REGION document / ASCII grid directly; the engine parses, validates and repairs | no tools; tests raw generation |

Every condition goes through the same validation and judging, so results are
comparable. Tool sets must be switchable per run.

Removed after review (2026-12-27): preset generators — `floorplan` (BSP room
subdivision) and `furnish` presets — because they narrow the space of designs
a model will produce. Replaced by compositional tools (footprint shapes,
`partition`, `dress`, `connect`). They could return as a deliberately
constrained condition (T3-style) if we want to measure that effect.

## Structure generation

Complex structure layout (site reasoning, non-overlap, access rules, relation
solvers) is a separate task — see `docs/STRUCTURE_GENERATION.md`.

## Open questions

* Which smaller model (local vs. API) and its context budget.
* Size of the evaluation set; time budget relative to the FDG deadline
  (metadata 2027-01-04, paper 2027-01-11).
