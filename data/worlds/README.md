# Example worlds (round 4)

Ten new 50×50 regions written as **edit-command scripts** (`*.cmds`) — what a
director model would emit. Build with `sh tools/build_worlds.sh`; explore with
`./run.sh --region data/worlds/01_market_town.txt` (P play, T tools, Tab ASCII).

Round 4 practice: every interior dressed explicitly (`dress`), outdoor props
(wells, carts, stalls, tents, boats, lamps, hay, woodpiles, troughs,
scarecrows), hand-drawn footprint unions (`building rect:… rect:… circle:…`),
rivers as water `path`s (bridges only where intended or where `connect`
needs one), cliff *masses* for high ground, loops for rows and grids, and
`connect` at the end of every script.

| # | Region | Highlights |
|---|---|---|
| 01 | Stonebridge (market town) | deep river with one road bridge, stalls/carts/lamps in loops, union-footprint houses, round watchtower |
| 02 | Gullhaven (fishing village) | reedy lake, jetty, boats, net racks, smokehouse, boathouse, Old Tomas's lost boat |
| 03 | Ashwood Hollow (forest ruins) | dense forest field, ruined temple with pillars, ring of standing stones, stream, hunters' camp |
| 04 | Qasr Amal (desert oasis) | cliff mesas, palm oasis, sandstone houses, bazaar rows of stalls and tents, caravan stop |
| 05 | Highcloister (mountain monastery) | cliff masses, snow, cloister around a courtyard, bell tower, terraced fields in a loop |
| 06 | Reedmarsh (stilt swamp) | mud islands joined by boardwalk paths, witch's hut, drowned shrine |
| 07 | Millhaven Farm | two fields with crop rows in nested loops, barn with hay/troughs, farmhouse, orchard grid |
| 08 | Saint Vey's Rest (graveyard) | cross chapel from a drawn union, grave grid loops, locked mausoleum (key buried in a fresh grave) |
| 09 | Deepdelve (dwarven mine) | caverns, underground deep river (bridged by `connect`), partitioned halls, feast hall |
| 10 | Aurelian Palace | wing + parterre mirrored across the avenue, throne hall with pillars, fountain court, lamp avenue |

All validate: spawn reachable, no unreachable areas except the deliberately
locked mausoleum (08).

## Notes for the next review

* Structure layout (overlap-free placement, sensible adjacency) now belongs to
  Programmer 3 (`docs/STRUCTURE_GENERATION.md`); these scripts place
  structures by hand with care instead.
* `dress` now reports when it can't place everything (shown in the build
  output), so under-furnished rooms are visible.
* The desert mesas are still somewhat ragged next to buildings; height and
  cliff shaping could use another pass.
