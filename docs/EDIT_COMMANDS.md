# Edit command language

A line-based command language over the region editing API
(`src/world/region_edit.h`). The level editor's `:` console, the headless
`--apply` mode, and (optionally) the narrative director all use it.

Terrain/entity arguments accept a **glyph** (`T`) or an **id** (`tree`).
Lines starting with `#` are comments; markdown fences are skipped.

| Command | Effect |
|---|---|
| `terrain <x> <y> <terrain>` | set one tile |
| `brush <x> <y> <radius> <terrain>` | square brush, radius 0 = one tile |
| `line <x0> <y0> <x1> <y1> <radius> <terrain>` | line of brush stamps |
| `rect <x0> <y0> <x1> <y1> <terrain>` | filled rectangle (inclusive) |
| `fill <x> <y> <terrain>` | flood fill the contiguous area of same terrain |
| `place <entity> <x> <y> [key=value ...]` | place entity (replaces occupant); `type=` picks a specific type; `place @ x y` moves spawn |
| `remove <x> <y>` | remove entity at tile |
| `erase <x> <y> <radius>` | remove all entities in square |
| `move <x0> <y0> <x1> <y1>` | move an entity |
| `prop <x> <y> <key> <value>` | set entity property (`""` clears) |
| `spawn <x> <y>` | set player start |
| `meta <name\|biome\|description> <text...>` | region metadata |

Scripts never stop on the first error: each failing line is reported
(`EditScriptReport`: executed / failed / first error with line number), so a
director can be told exactly which tool calls failed and why.

## Example

```
meta name Whispering Meadow
rect 30 30 40 36 wall
rect 31 31 39 35 floor
terrain 35 36 door
place N 24 24 type=elder name="Old Gardener" tag=opp1
prop 24 24 dialogue "The garden is dying...|Will you help?"
```

Headless: `./build/asciigame --region in.txt --apply cmds.txt --out out.txt`
(exit code 2 if any command failed).
