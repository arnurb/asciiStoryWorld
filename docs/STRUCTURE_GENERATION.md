# Complex structure generation — handed to Programmer 3

Owner: **Programmer 3** (decided 2026-12-27). Goal: iterate on the most
interesting ways to lay out complex structures (castles, towns, monasteries,
dungeons) so rooms and buildings make sense together and never overlap.

## Problems observed (round 3 castle)

* **Overlap**: the kitchen garden and the keep both claimed the same column;
  nothing knows a space is taken, so later commands overwrite earlier ones.
* **Nonsensical connections**: `connect` opened the cheapest wall — from the
  garden straight into the throne room. It optimises distance, not meaning.

## Options discussed (none committed)

| | Approach | Idea | Notes |
|---|---|---|---|
| A | Space claims + find-a-spot | every structure claims footprint + margin; later placements fail on overlap or ask for a free spot matching predicates (size, near X, on land, facing road) | cheap; also fixes "hut in the lake" |
| B | Relation solver (asciiStructure-like) | components with size ranges + relations (inside, adjacent dir, near, far, faces, reached_through); solver claims space, existing tools build | global intent; must handle no-solution |
| C | Zoning tree | nested zones first (outer bailey, inner bailey, service yard), buildings inside | legible, can be boxy |
| D | Access graph / privacy depth | spaces tagged public / service / semi-private / private / secure; doors and `connect` only link compatible spaces | fixes throne-room-to-farm directly |
| E | Plan first, as text | model writes a short site plan before commands; engine checks it | prompt-only |
| F | Grammars / mission graphs | rule expansion; lock → key → boss graphs for dungeons | heavier; may feel preset |

Programmer 1's suggestion was A + D first, B on top as an optional layer — but
the direction is Programmer 3's to explore. Keep in mind rubric principle P6:
tools should not narrow the design space.

## Open questions from the discussion

1. Order: A + D first, or straight to a relation solver?
2. Access vocabulary: small fixed set vs. free-form.
3. Solver failure: fail with explanation vs. relax the weakest relation.
4. Reuse asciiStructure code vs. reimplement the idea natively.
