# Example worlds (round 5)

Ten 50×50 regions written as short **edit-command scripts** (`*.cmds`), as a
smaller model would write them: tools only, no hand-drawn complex structures.
Cities and castles wait for the structure generator (Programmer 3,
`docs/STRUCTURE_GENERATION.md`). Build with `sh tools/build_worlds.sh`;
explore with `./run.sh --region data/worlds/01_reed_harbour.txt` (P play,
T tools, Tab ASCII).

Each script's header says which tools it exercises. Round 5 tool behaviour
these examples rely on:

* `connect` keeps the ground in front of every door clear, including doors it
  made itself; `validate` reports `door fronts blocked`.
* `building … join` (on by default; `nojoin` turns it off): a wall shared
  with a neighbouring room gets a door. Wings built with `door=none` open
  into the hall.
* A road (cobblestone or gravel) that crosses a building footprint gets one
  doorway where it meets each wall, so gatehouses can be walked through.
* `building … window=stained_window` overrides the window type.
* `dress … bench:N@rows`: rows on every other line with a centre aisle.
* `path … route`: goes around water, walls, hedges and fences, keeping to the
  straight line where it can.
* `outline` and rectangle outlines never cut a road: a fence becomes a gate,
  a wall an open doorway, a hedge or cliff a gap.
* Paths never knock down walls, doors, fences or indoor floors (only water
  washes them away). `exits` trails wear the grass, so they show.
* `bands … in=rect:… fade=N` tapers high bands out towards the area's edge,
  so there's no straight cut-off.
* `cave` leaves the outside of its rock mass ragged rather than boxed.

| # | Region | Tools exercised |
|---|---|---|
| 01 | Reed Harbour (fishing hamlet) | `bands` shoreline, hut row in a loop, door fronts cleared, routed path to the lake between huts, boats/ducks scattered on water |
| 02 | Willow Fen (swamp) | `noise` with the new dark mud base, willows growing in shallow water, dirt-blob hummocks, routed trail |
| 03 | Hill Pasture (farm) | fenced paddocks in a loop with gates, cows/sheep/pigs/horses scattered inside each pen, hen run, barn, farmhouse |
| 04 | Saint Aldric's (chapel) | stained glass, altar and lectern, `bench@rows` with an aisle, walled churchyard that opens where the path crosses, grave grid |
| 05 | Abbey of the Ridge (monastery) | faded cliff ridge, hall with three doorless wings joined through shared walls, scriptorium, dormitory, cloister hedge with road gaps, monks, bell |
| 06 | Palm Wells (desert oasis) | palms around a spring, caravan road routed around the pool, sandstone houses, tents |
| 07 | Serpent Shrine (forest) | forest noise, ruin, ring of standing stones, altar, exit trails, snakes |
| 08 | Greystep Quarry (hills) | stone bands, stones/boulders, ragged cave in a rock mass, foreman's hut |
| 09 | Kingsroad Toll (gatehouse) | wall line across a road, gatehouse astride it with doorways where the road runs through, partition with a door |
| 10 | Ashcombe Manor (manor house) | joined wings, hedged garden, drive routed around the fountain and through hedge gaps |

All ten build with no failed commands and validate: spawn reachable, no
unreachable entities, no blocked door fronts.
