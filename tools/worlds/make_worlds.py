#!/usr/bin/env python3
"""
make_worlds.py — ten hand-designed example worlds (one 50x50 region each).

    python3 tools/worlds/make_worlds.py          # writes data/worlds/*.txt + report

Each world explores a different macro STRUCTURE (hub, divider, islands, grid,
corridors, landmark, hazard paths, maze, organic clearings, patchy wetland)
and seeds interaction opportunities for different play styles. Entities carry
the properties their interactions would need, even where the engine can't act
on them yet — that gap is the point of the exercise:

    name, dialogue ("line|line"), wants, gives      NPC conversation / trade
    text                                            signs, notes, graves, books
    contains, locked                                containers
    opens="x,y"                                     key -> locked door/gate at x,y
    hidden="yes"                                    buried: needs digging to find
    behavior, home                                  creature AI intent
    hook                                            play style this invites (analysis)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from worldlib import ROOT, World, W, H  # noqa: E402

OUT = os.path.join(ROOT, "data", "worlds")


# ---------------------------------------------------------------- helpers
def meadow_base(w, grass=0.75, seed=0):
    """Dirt everywhere with noise-driven grass cover."""
    n = w.noise(9, 3, seed)
    w.bands(n, [(1 - grass, None), (1.0, "grass")])
    return n


def exits(w, sides, tid="dirt", width=2):
    """Trails that run off the map edges (where new regions will attach)."""
    cx, cy = W // 2, H // 2
    for s in sides:
        end = {"n": (cx, 0), "s": (cx, H - 1), "w": (0, cy), "e": (W - 1, cy)}[s]
        w.path([(cx, cy), end], tid, width, wobble=2)


# ================================================================ 01
def w01_crossroads():
    """RADIAL HUB: spawn at a camp; five equidistant activity zones."""
    w = World("The Crossroads", "meadow",
              "A quiet crossroads camp. Paths lead to a pond, a garden, a hamlet, old ruins and the forest edge.",
              seed=101)
    meadow_base(w, 0.8)
    w.scatter("tall_grass", 0.05)
    w.scatter("flowers", 0.03)
    cx, cy = 25, 25
    for (tx, ty) in ((10, 10), (40, 10), (10, 40), (40, 40), (25, 2), (25, 47), (2, 25), (47, 25)):
        w.path([(cx, cy), (tx, ty)], "dirt", 2, wobble=1)
        w.path([(cx, cy), (tx, ty)], "none_cover", 2, wobble=0)
    # camp
    w.disk(cx, cy, 3, "gravel")
    w.disk(cx, cy, 3, "none_feature")
    w.place("campfire", cx, cy)
    w.place("bed", cx - 2, cy + 1, name="Bedroll")
    w.place("chest", cx + 2, cy + 1, contains="bread,rope,map", hook="explore")
    w.place("sign", cx + 1, cy - 2, text="N: forest  E: lake shore  S: old road  W: hills. Pond NE, garden NW, hamlet SE, ruins SW.",
            hook="explore")
    w.spawn = (cx - 1, cy)
    # NE pond + dock
    w.disk(39, 11, 6, "sand", jitter=1)
    w.disk(39, 11, 5, "water", jitter=1)
    w.line(33, 13, 37, 12, "bridge")
    w.place("fishing_rod", 34, 13, hook="fishing")
    w.place("note", 41, 9, text="A bottle bobbing in the pond. Inside: 'The key sleeps under the dead tree.'", hidden="yes",
            hook="mystery")
    w.place("duck", 42, 13, behavior="swim")
    w.place("duck", 37, 8, behavior="swim")
    # NW garden
    w.rect(6, 6, 15, 13, "dirt")
    w.rect(6, 6, 15, 13, "none_cover")
    w.frame(5, 5, 16, 14, "fence")
    w.clear_feature(16, 10)
    w.set(16, 10, "gate")
    for y in (7, 9, 11, 13):
        w.line(7, y, 14, y, "tilled_soil")
    w.place("seed", 8, 8, hook="garden")
    w.place("watering_can", 14, 12, hook="garden")
    w.scatter("bush", 0.25, where=lambda x, y: 2 <= x <= 18 and 15 <= y <= 19 and w.has(x, y, "grass"))
    # SE hamlet
    w.building(34, 33, 40, 38, doors=[(37, 33)])
    w.building(42, 36, 47, 41, doors=[(42, 38)])
    w.place("villager", 37, 35, name="Mira", dialogue="Welcome, traveller.|The pond fish bite at dawn.|Have you seen the ruins? Nobody goes there.",
            hook="social")
    w.place("merchant", 44, 38, name="Old Fenn", dialogue="Fish for coin, coin for tools.", wants="fish", gives="coins",
            hook="social")
    w.place("bed", 35, 37)
    w.place("chest", 46, 40, contains="axe", locked="yes", hook="social")
    # SW ruins
    w.rect(4, 32, 18, 46, "stone")
    w.scatter("moss", 0.4, where=lambda x, y: 4 <= x <= 18 and 32 <= y <= 46)
    w.ruin(6, 34, 16, 44, decay=0.3)
    w.building(9, 37, 13, 41, wall="stone_wall", floor="cobblestone", doors=[(11, 37, "door_locked")])
    w.place("altar", 11, 39, text="Three hollows, shaped like gems.", hook="mystery")
    w.place("gem", 10, 40, hook="mystery")
    w.place("grave", 7, 45, text="Here lies the last warden. 'Look beneath the withered one.'", hook="mystery")
    w.set(19, 44, "dead_tree")
    w.place("key", 19, 45, hidden="yes", opens="11,37", hook="mystery")
    w.place("shovel", 20, 30, hook="mystery")
    # E forest edge with deer, wolf den in far corner
    w.scatter("tree", 0.35, where=lambda x, y: x >= 44 and y < 30)
    w.scatter("pine", 0.15, where=lambda x, y: x >= 44 and y < 30)
    w.place("deer", 45, 18, behavior="graze")
    w.place("deer", 47, 22, behavior="graze")
    w.place("wolf", 48, 46, behavior="guard", home="48,46", hook="threat")
    w.place("bone", 47, 47)
    w.note("Radial hub: every hook ~15 tiles from spawn so first direction reflects preference, not proximity.")
    w.note("Needs: pickup, inspect/read, talk, trade (wants/gives), fishing, dig (hidden), key->locked door, plant/water.")
    return w


# ================================================================ 02
def w02_river_valley():
    """DIVIDER: a river splits tame farmland (W) from wild forest (E)."""
    w = World("Millbrook Valley", "valley",
              "A river cuts the valley in two: tidy farms to the west, untamed forest to the east.", seed=202)
    meadow_base(w, 0.85, 1)
    pts = w.river((24, 0), (27, 49), width=4, wobble=4)
    # west farms
    for i, (x0, y0) in enumerate(((3, 4), (3, 18), (12, 30))):
        w.rect(x0, y0, x0 + 10, y0 + 8, "none_cover")
        w.frame(x0 - 1, y0 - 1, x0 + 11, y0 + 9, "fence")
        w.clear_feature(x0 + 11, y0 + 4)
        w.set(x0 + 11, y0 + 4, "gate")
        for y in range(y0, y0 + 9, 2):
            w.line(x0, y, x0 + 10, y, "tilled_soil")
    w.building(3, 38, 10, 45, doors=[(10, 41)])
    w.place("villager", 6, 41, name="Farmer Ada", dialogue="Crows ate half my seed.|If you plant the east rows, I'll share the harvest.",
            wants="seed", gives="bread", hook="garden")
    w.place("bed", 4, 44)
    w.building(13, 41, 20, 47, wall="wood_wall", floor="floor", doors=[(16, 41)])
    w.place("chest", 18, 45, contains="seed,seed,seed", hook="garden")
    w.place("sign", 16, 40, text="Barn. Keep the gate shut.")
    # mill straddling the river
    my = 14
    mx = next(x for x in range(W) if w.has(x, my, "water"))
    w.line(mx - 3, my, mx + 6, my, "bridge")
    w.building(mx + 6, my - 3, mx + 11, my + 3, doors=[(mx + 6, my)])
    w.place("villager", mx + 9, my, name="Miller Tobin", dialogue="The wheel's jammed with something. Fish it out and I'll pay.",
            wants="key", hook="social")
    w.place("key", mx + 1, my + 3, hidden="yes", text="Tangled in reeds", hook="mystery")
    # ford downstream marked with stones on the banks
    w.place("sign", 30, 38, text="Ford. Mind the current.")
    # east wild forest
    f = w.noise(7, 3, 5)
    w.scatter("tree", 0.55, where=lambda x, y: x > 32, field=f, lo=0.45)
    w.scatter("pine", 0.3, where=lambda x, y: x > 36, field=f, lo=0.6)
    w.scatter("bush", 0.08, where=lambda x, y: x > 32)
    w.building(40, 30, 45, 35, doors=[(40, 32)])
    w.place("campfire", 38, 32)
    w.place("villager", 42, 33, name="Hunter Rook", dialogue="Wolves took my dog. Bring me three pelts and I'll teach you to track.",
            wants="meat", hook="threat")
    for (x, y) in ((36, 8), (44, 12), (39, 22)):
        w.place("deer", x, y, behavior="graze")
    w.place("wolf", 46, 44, behavior="hunt", hook="threat")
    w.place("wolf", 44, 46, behavior="hunt", hook="threat")
    w.place("duck", pts[3][0], pts[3][1], behavior="swim")
    w.place("fishing_rod", mx - 2, my + 1, hook="fishing")
    w.spawn = (8, 26)
    exits(w, "nsw")
    w.note("Divider structure: crossing the river (bridge, mill or ford) is a measurable decision between tame and wild.")
    w.note("Wants a current/deep-water mechanic so the ford matters; NPC 'wants' quests; harvesting crops.")
    return w


# ================================================================ 03
def w03_archipelago():
    """ISLANDS: fragmented land in a shallow sea; bridges and wading."""
    w = World("The Shoals", "coast", "A scatter of islands in warm shallows. A lighthouse, a wreck, and something on the far isle.",
              ground="water", seed=303)
    n = w.noise(8, 3, 2)
    islands = [(10, 10, 6), (36, 9, 5), (24, 25, 7), (9, 38, 5), (40, 38, 6), (44, 23, 3)]
    for (cx, cy, r) in islands:
        w.disk(cx, cy, r + 1.5, "sand", jitter=1.2)
        w.disk(cx, cy, r - 0.5, "dirt", jitter=1.0)
    w.bands(n, [(0.35, None), (1.0, "grass")], where=lambda x, y: w.base[y][x] == "dirt")
    w.scatter("tree", 0.18, where=lambda x, y: w.has(x, y, "grass"))
    w.scatter("stones", 0.05, where=lambda x, y: w.base[y][x] == "sand")
    # bridges between some islands
    w.line(16, 12, 30, 10, "bridge")
    w.line(24, 32, 24, 34, "bridge")
    w.line(30, 26, 41, 23, "bridge")
    # lighthouse (central isle)
    w.building(21, 22, 27, 28, wall="stone_wall", floor="cobblestone", doors=[(24, 28)])
    w.place("villager", 24, 25, name="Keeper Wren", dialogue="The light's been dark three nights.|Bring oil from the wreck and I'll show you the far isle.",
            wants="potion", hook="social")
    w.place("campfire", 23, 24, name="Lamp")
    w.spawn = (24, 30)
    # wreck on SW isle
    w.ruin(6, 35, 12, 40, decay=0.5, wall="wood_wall")
    w.place("chest", 9, 37, contains="potion,coins", hook="explore")
    w.place("note", 7, 39, text="Captain's log: 'We struck the shoal chasing the green light on the eastern isle.'", hook="mystery")
    # treasure isle NE
    w.place("sign", 36, 6, text="X marks nothing. Dig where the gulls don't land.", hook="mystery")
    w.place("coins", 38, 11, hidden="yes", hook="mystery")
    w.place("shovel", 9, 12, hook="mystery")
    # far isle (E) with altar + ghost: reachable only by wading
    w.place("altar", 44, 23, text="A green flame flickers over the stone.", hook="mystery")
    w.place("ghost", 45, 22, behavior="drift", hook="mystery")
    # fishing + ducks
    w.place("fishing_rod", 19, 11, hook="fishing")
    for (x, y) in ((30, 18), (14, 30), (33, 44)):
        w.place("duck", x, y, behavior="swim")
    w.place("snake", 40, 40, behavior="lurk", hook="threat")
    w.note("Islands: water is wadeable now, so isolation is weak. Needs DEEP water (unwalkable/swim cost) + boats/rafts.")
    w.note("Lighthouse quest chain: wreck -> oil -> keeper -> reveals far isle. Needs quest state.")
    return w


# ================================================================ 04
def w04_walled_town():
    """GRID: dense walled town with streets, plaza, interiors."""
    w = World("Highgate", "town", "A walled market town. Guards at the gates, gossip in the square, a house nobody enters.",
              seed=404)
    meadow_base(w, 0.9, 3)
    w.rect(4, 4, 45, 45, "dirt")
    w.rect(4, 4, 45, 45, "none_cover")
    w.frame(4, 4, 45, 45, "stone_wall")
    for (x, y) in ((25, 4), (25, 45)):
        w.clear_feature(x, y)
        w.set(x, y, "gate")
        w.place("guard", x + 1, y + (1 if y == 4 else -1), name="Gate Guard",
                dialogue="State your business.|Curfew at dusk. The north gate locks.", hook="social")
    # street grid
    for x in (12, 25, 37):
        w.rect(x - 1, 5, x + 1, 44, "cobblestone")
    for y in (14, 25, 36):
        w.rect(5, y - 1, 44, y + 1, "cobblestone")
    # plaza
    w.rect(19, 19, 31, 31, "cobblestone")
    w.ring(25, 25, 2.2, "flowers")
    w.place("sign", 25, 25, text="Notice board: 'Missing: the clockmaker. Reward.' 'Rats in the cellars.' 'Lost key, ask at the tavern.'",
            hook="mystery")
    for (x, y, n, d, wants) in ((21, 22, "Grocer Pim", "Apples! Fresh apples!", "coins"),
                                (29, 22, "Smith Hal", "Blades sharpened, tools mended.", "coins"),
                                (21, 28, "Herbalist Ivy", "Bring me flowers and I'll brew you something.", "flower")):
        w.place("merchant", x, y, name=n, dialogue=d, wants=wants, hook="social")
    # blocks of houses
    blocks = [(6, 6), (14, 6), (27, 6), (39, 6), (6, 16), (39, 16), (6, 27), (39, 27), (6, 38), (14, 38), (27, 38), (39, 38)]
    for i, (bx, by) in enumerate(blocks):
        x1, y1 = min(bx + 8, 44), min(by + 6, 44)
        if bx == 14 or bx == 27:
            x1 = bx + 8
        w.building(bx, by, x1 - 1, y1, doors=[((bx + x1 - 1) // 2, y1 if by < 25 else by)])
        if i % 3 == 0:
            w.place("villager", bx + 2, by + 2, name=["Nell", "Joss", "Quin", "Bea"][i // 3],
                    dialogue="Nice day.|Don't go near the clockmaker's.|The tavern has the best stew.", hook="social")
        if i % 4 == 1:
            w.place("bed", bx + 1, by + 1)
    # tavern (big)
    w.building(27, 27, 35, 34, floor="floor", doors=[(31, 27)])
    w.place("villager", 31, 30, name="Barkeep Lou", dialogue="Room's two coins.|Lost key? Fenwick dropped one down the well.",
            hook="social")
    for x in (29, 33):
        w.place("bed", x, 33)
    # the clockmaker's house: locked, key in a rat-infested cellar corner
    w.building(14, 27, 20, 33, wall="stone_wall", floor="cobblestone", doors=[(17, 27, "door_locked")])
    w.place("note", 16, 31, text="Clockmaker's diary: 'They are coming up through the floor.'", hook="mystery")
    w.place("chest", 19, 32, contains="gem,note", locked="yes", hook="mystery")
    w.place("key", 42, 43, opens="17,27", hidden="yes", hook="mystery")
    for (x, y) in ((43, 42), (41, 44), (44, 40)):
        w.place("rat", x, y, behavior="skitter", hook="threat")
    w.spawn = (25, 43)
    w.note("Grid town: many NPCs -> social traces. Needs NPC schedules, curfew/time of day, shops UI, rumours.")
    w.note("A 'well' tile would help (lost key down the well). Interiors want furniture tiles (tables, shelves).")
    return w


# ================================================================ 05
def w05_desert_canyon():
    """CORRIDORS: canyon walls funnel movement; oasis as the safe centre."""
    w = World("Sunscar Canyon", "desert", "Red canyons around a hidden oasis. An old mine, a nomad camp, bones in the sand.",
              ground="sand", seed=505)
    n = w.noise(7, 3, 4)
    # mesas = stone with cliff walls (stone_wall stands in for a cliff tile)
    w.bands(n, [(0.62, None), (1.0, "stone")])
    for y in range(H):
        for x in range(W):
            if w.base[y][x] == "stone" and any(w.inb(x + dx, y + dy) and w.base[y + dy][x + dx] == "sand"
                                                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                w.set(x, y, "stone_wall")
    w.scatter("gravel", 0.4, where=lambda x, y: w.base[y][x] == "stone")
    w.scatter("cactus", 0.05, where=lambda x, y: w.base[y][x] == "sand")
    w.scatter("stones", 0.04, where=lambda x, y: w.base[y][x] == "sand")
    w.scatter("dead_tree", 0.01, where=lambda x, y: w.base[y][x] == "sand")
    # carve a winding main canyon through everything
    w.path([(0, 8), (14, 14), (22, 24), (35, 30), (49, 41)], "sand", 3, wobble=2)
    w.path([(0, 8), (14, 14), (22, 24), (35, 30), (49, 41)], "none_feature", 3, wobble=0)
    w.path([(22, 24), (20, 40), (24, 49)], "sand", 3, wobble=2)
    for y in range(H):
        for x in range(W):
            if w.base[y][x] == "sand" and w.feat[y][x] == "stone_wall":
                w.clear_feature(x, y)
    # oasis
    w.disk(24, 24, 5, "dirt", jitter=1)
    w.disk(24, 24, 5, "none_feature")
    w.disk(24, 24, 4.5, "grass", jitter=1)
    w.disk(24, 24, 2.2, "water")
    w.ring(24, 24, 3.6, "tree")
    w.place("duck", 24, 24, behavior="swim")
    w.spawn = (20, 21)
    # nomad camp
    w.building(30, 26, 34, 30, wall="wood_wall", floor="floor", doors=[(30, 28)])
    w.place("campfire", 28, 28)
    w.place("merchant", 32, 28, name="Nomad Sabi", dialogue="Water is worth more than gold here.|Trade you a map for a gem.",
            wants="gem", gives="note", hook="social")
    # abandoned mine in a mesa, locked
    w.rect(38, 8, 46, 14, "stone")
    w.building(39, 9, 45, 13, wall="stone_wall", floor="gravel", doors=[(42, 13, "door_locked")])
    w.place("sign", 42, 15, text="SUNSCAR MINE — CLOSED BY ORDER", hook="mystery")
    w.place("gem", 41, 10, hook="mystery")
    w.place("pickaxe", 44, 11, hook="explore")
    w.place("key", 8, 44, hidden="yes", opens="42,13", hook="mystery")
    w.place("bone", 9, 43, text="A miner's skeleton clutching a torn map.", hook="mystery")
    for (x, y) in ((12, 30), (36, 38), (5, 12)):
        w.place("snake", x, y, behavior="lurk", hook="threat")
    w.place("bat", 41, 11, behavior="roost")
    w.place("note", 16, 15, text="Water runs downhill to the green heart of the canyon.", hook="explore")
    w.note("Corridors: canyon walls channel movement, making route choice legible. Uses stone_wall as a cliff stand-in;")
    w.note("needs a natural CLIFF/rock-face tile, heat/thirst (optional), mining (pickaxe on rock).")
    return w


# ================================================================ 06
def w06_tundra_lodge():
    """LANDMARK: open snowfield organised around a frozen lake."""
    w = World("Whitewater Reach", "tundra", "A frozen lake under pale skies. A hunter's lodge, fishing holes, and wolves in the pines.",
              seed=606)
    n = w.noise(10, 3, 6)
    w.bands(n, [(0.25, "stone"), (1.0, None)])
    w.disk(25, 24, 10, "ice", jitter=1.5)
    w.scatter("snow", 0.95, where=lambda x, y: w.base[y][x] in ("dirt", "stone"))
    w.scatter("snow", 0.3, where=lambda x, y: w.base[y][x] == "ice")
    for (x, y) in ((22, 21), (28, 26), (25, 29), (19, 26)):
        w.set(x, y, "water")
        w.place("sign", x + 1, y, text="Fishing hole", hook="fishing") if (x, y) == (22, 21) else None
    w.scatter("pine", 0.45, where=lambda x, y: w.base[y][x] == "dirt" and (y < 10 or x > 40), field=n, lo=0.35)
    w.scatter("boulder", 0.03, where=lambda x, y: w.base[y][x] in ("stone", "dirt"))
    w.scatter("dead_tree", 0.02, where=lambda x, y: w.base[y][x] == "dirt")
    # lodge
    w.rect(5, 36, 14, 44, "dirt")
    w.building(6, 37, 13, 43, doors=[(13, 40)])
    w.place("campfire", 9, 40, name="Hearth")
    w.place("bed", 7, 38)
    w.place("villager", 11, 41, name="Trapper Ulla", dialogue="Ice is thin by the reeds.|Wolves come down at night now. Something drives them.",
            wants="meat", gives="fishing_rod", hook="social")
    w.place("chest", 7, 42, contains="meat,rope", hook="explore")
    w.place("fishing_rod", 15, 40, hook="fishing")
    w.spawn = (15, 41)
    # frozen shrine on lake island
    w.disk(31, 19, 1.8, "stone")
    w.place("altar", 31, 19, text="A figure frozen inside the ice, holding a horn.", hook="mystery")
    # wolf pack north, deer east
    for (x, y) in ((20, 4), (24, 3), (22, 6)):
        w.place("wolf", x, y, behavior="pack", home="22,4", hook="threat")
    for (x, y) in ((44, 30), (46, 35), (42, 38)):
        w.place("deer", x, y, behavior="graze")
    w.place("bear", 45, 6, behavior="sleep", home="45,6", hook="threat")
    w.place("note", 33, 44, text="Tracks lead north. Big ones.", hook="explore")
    exits(w, "nes", "none_feature", 1)
    w.note("Landmark: the lake is visible from everywhere and anchors orientation. Needs thin-ice hazard, cold/warmth,")
    w.note("footprint/track decals, ice fishing (rod on water hole), day/night for the wolves.")
    return w


# ================================================================ 07
def w07_volcanic_forge():
    """HAZARD PATHS: lava rivers carve the map; bridges are chokepoints."""
    w = World("Emberfall", "volcanic", "Rivers of lava split blackened stone. A smith works an ancient forge; a shrine burns on an island.",
              ground="stone", seed=707)
    n = w.noise(8, 3, 7)
    w.bands(n, [(0.3, "dirt"), (1.0, None)])
    w.scatter("gravel", 0.5, where=lambda x, y: w.base[y][x] == "stone")
    w.scatter("dead_tree", 0.05, where=lambda x, y: w.base[y][x] in ("dirt", "stone"))
    w.scatter("stones", 0.06)
    a = w.river((0, 12), (49, 20), width=3, wobble=3, banks=None)
    b = w.river((12, 49), (30, 0), width=3, wobble=3, banks=None)
    for y in range(H):
        for x in range(W):
            if w.base[y][x] == "water":
                w.set(x, y, "lava")
    # bridges (chokepoints)
    for (x, y, dx, dy) in ((8, 12, 0, 1), (40, 18, 0, 1), (21, 30, 1, 0), (26, 10, 1, 0)):
        for k in range(-3, 4):
            xx, yy = x + dx * k, y + dy * k
            if w.inb(xx, yy) and w.base[yy][xx] == "lava":
                w.set(xx, yy, "bridge")
    # forge
    w.rect(34, 30, 46, 42, "stone")
    w.building(35, 31, 44, 39, wall="stone_wall", floor="cobblestone", doors=[(39, 31)])
    w.place("campfire", 37, 34, name="Forge")
    w.place("villager", 41, 35, name="Smith Kael", dialogue="This forge was built by giants.|Bring me ore from the shrine isle and I'll forge you a blade.",
            wants="gem", gives="sword", hook="social")
    w.place("chest", 43, 38, contains="pickaxe,meat", hook="explore")
    w.spawn = (39, 43)
    # shrine isle ringed by lava, one bridge
    w.disk(10, 38, 6, "lava")
    w.disk(10, 38, 3.5, "stone")
    w.line(14, 38, 19, 38, "bridge")  # spans the isle moat and the lava river beside it
    w.place("altar", 10, 38, text="Words carved deep: 'Feed the mountain, and it will sleep.'", hook="mystery")
    w.place("gem", 9, 37, hook="mystery")
    w.place("ghost", 11, 39, name="Ember wisp", behavior="drift", hook="threat")
    for (x, y) in ((5, 5), (30, 25)):
        w.place("bat", x, y, behavior="roost")
    w.place("slime", 22, 40, behavior="ooze", hook="threat")
    w.place("note", 30, 44, text="The bridges groan. One more eruption and they'll go.", hook="mystery")
    w.note("Hazard paths: lava + few bridges make every crossing a choice. Needs lava damage, heat, bridge collapse events")
    w.note("(a Type-B director intervention: 'the bridge burns'). Mining/forging recipes.")
    return w


# ================================================================ 08
def w08_labyrinth():
    """MAZE: ruined labyrinth with a sealed heart, keys in dead ends."""
    w = World("The Sunken Labyrinth", "ruins", "Moss-eaten corridors spiral toward a sealed chamber. Something whispers at its heart.",
              ground="stone", seed=808)
    w.scatter("moss", 0.35)
    w.scatter("gravel", 0.15)
    cells = w.maze(1, 1, 16, 16, cell=3, wall="stone_wall", braid=0.08)
    # ruin it a little
    for y in range(H):
        for x in range(W):
            if w.feat[y][x] == "stone_wall" and 2 < x < 47 and 2 < y < 47 and w.rng.random() < 0.06:
                w.set(x, y, "stones")
    # central sealed chamber
    w.building(20, 20, 28, 28, wall="stone_wall", floor="cobblestone", doors=[(24, 20, "door_locked"), (24, 28, "door_locked")])
    w.place("altar", 24, 24, text="Two keyholes, worn smooth. A voice: 'Bring what was divided.'", hook="mystery")
    w.place("ghost", 23, 23, name="The Whisper", dialogue="...lost... both halves...", behavior="drift", hook="mystery")
    w.place("chest", 26, 26, contains="gem,gem,potion", locked="yes", hook="explore")
    # keys + notes in far dead ends
    w.place("key", 2, 47, opens="24,20", name="Sun key", hook="mystery")
    w.place("key", 47, 2, opens="24,28", name="Moon key", hook="mystery")
    w.place("note", 2, 2, text="I mapped the west half. The sun key lies where the maze begins and ends.", hook="mystery")
    w.place("note", 47, 47, text="Moon key: north-east. Mind the bats.", hook="mystery")
    for (x, y) in ((10, 40), (40, 10), (30, 35), (15, 15)):
        w.place("grave", x, y, text="Unnamed. Moss fills the letters.", hook="mystery")
    for (x, y) in ((44, 5), (40, 4), (8, 30)):
        w.place("bat", x, y, behavior="roost", hook="threat")
    for (x, y) in ((33, 41), (12, 22)):
        w.place("rat", x, y, behavior="skitter", hook="threat")
    w.place("potion", 37, 19, hook="explore")
    w.spawn = (1 + 3 * 8 + 1, 1 + 3 * 15 + 1)
    w.clear_feature(*w.spawn)
    for x in range(22, 27):  # open the south edge so the player can enter from outside
        w.clear_feature(x, 49)
    w.note("Maze: pure exploration/puzzle traces (dead ends, backtracking). Needs fog of war + automap, two-key lock,")
    w.note("ghost dialogue. A great test for 'player ignores the mystery' (they can just leave by the edges).")
    return w


# ================================================================ 09
def w09_forest_groves():
    """ORGANIC CLEARINGS: dense forest, trails link glades with distinct functions."""
    w = World("Elderwood", "forest", "An old forest where trails wind between glades: a hermit's hut, a stone circle, a bear's den.",
              seed=909)
    meadow_base(w, 0.9, 9)
    n = w.noise(6, 3, 9)
    w.scatter("tree", 0.7, field=n, lo=0.3)
    w.scatter("pine", 0.5, field=n, lo=0.55)
    w.scatter("bush", 0.06)
    glades = {"start": (8, 42), "hermit": (12, 12), "circle": (27, 23), "spring": (41, 10), "den": (42, 40), "grove": (25, 44)}
    for (gx, gy) in glades.values():
        w.disk(gx, gy, 4.5, "none_feature", jitter=1)
    order = ["start", "grove", "circle", "hermit", "spring", "circle", "den"]
    for a, b in zip(order, order[1:]):
        w.path([glades[a], glades[b]], "none_feature", 2, wobble=2)
        w.path([glades[a], glades[b]], "none_cover", 1, wobble=0)
    w.spawn = glades["start"]
    w.place("sign", 10, 42, text="Trail markers: owl (hermit), stone (circle), paw (danger).", hook="explore")
    # hermit
    hx, hy = glades["hermit"]
    w.building(hx - 3, hy - 2, hx + 2, hy + 2, doors=[(hx, hy + 2)])
    w.place("elder", hx - 1, hy, name="Hermit Oswin", dialogue="The circle hums at night.|Bring me a flower from the spring and I'll tell you why.",
            wants="flower", hook="social")
    w.scatter("tilled_soil", 0.6, where=lambda x, y: hx + 3 <= x <= hx + 5 and hy - 2 <= y <= hy + 2)
    # stone circle
    cx, cy = glades["circle"]
    w.ring(cx, cy, 3, "boulder")
    w.place("altar", cx, cy, text="Moss-covered stone, warm to the touch.", hook="mystery")
    w.disk(cx, cy, 2.5, "moss") if False else None
    # spring
    sx, sy = glades["spring"]
    w.disk(sx, sy, 2, "water")
    w.ring(sx, sy, 3, "flowers")
    w.place("flower", sx + 3, sy, name="Moonbloom", hook="garden")
    w.place("deer", sx - 3, sy + 2, behavior="graze")
    # bear den
    dx, dy = glades["den"]
    w.scatter("stones", 0.3, where=lambda x, y: abs(x - dx) < 4 and abs(y - dy) < 4)
    w.place("bear", dx, dy, behavior="sleep", home=f"{dx},{dy}", hook="threat")
    w.place("bone", dx + 1, dy + 1)
    w.place("chest", dx - 2, dy - 1, contains="coins,gem", hook="explore")
    # berry grove
    gx, gy = glades["grove"]
    w.scatter("bush", 0.6, where=lambda x, y: abs(x - gx) < 4 and abs(y - gy) < 3)
    w.place("apple", gx, gy, hook="garden")
    w.place("deer", gx + 2, gy - 2, behavior="graze")
    w.place("wolf", 44, 25, behavior="hunt", hook="threat")
    w.note("Organic clearings: trees are walkable but block sight, so glades are discovered, not seen. Needs FOV/fog,")
    w.note("trail markers as readable decals, foraging (bushes -> berries), animal behaviours (sleeping bear).")
    return w


# ================================================================ 10
def w10_swamp():
    """PATCHY WETLAND: water/mud mosaic, boardwalks, a witch on stilts."""
    w = World("Mirefen", "swamp", "Black water, rotting trees and boardwalks. Lights drift over the bog; a witch lives at its heart.",
              seed=1010)
    n = w.noise(5, 3, 10)
    w.bands(n, [(0.45, "water"), (1.0, None)])
    w.scatter("moss", 0.55, where=lambda x, y: w.base[y][x] == "dirt")
    w.scatter("grass", 0.25, where=lambda x, y: w.base[y][x] == "dirt" and not w.cover[y][x])
    w.scatter("dead_tree", 0.12, where=lambda x, y: w.base[y][x] == "dirt")
    w.scatter("tall_grass", 0.25, where=lambda x, y: w.has(x, y, "grass"))
    # boardwalk network
    for pts in ([(0, 25), (14, 25), (24, 24)], [(24, 24), (24, 10), (30, 2)], [(24, 24), (38, 30), (49, 30)],
                [(24, 24), (20, 40), (14, 49)]):
        w.path(pts, "bridge", 1, wobble=1)
    # witch hut on an island
    w.disk(24, 24, 4, "dirt")
    w.disk(24, 24, 4, "none_feature")
    w.disk(24, 24, 4, "moss")
    w.building(22, 22, 26, 26, doors=[(24, 26)])
    w.place("elder", 24, 24, name="Mother Sallow", dialogue="Lost, are we?|Bring me a slime's heart and a moonbloom, and I'll brew your way home.",
            wants="potion", gives="key", hook="social")
    w.place("campfire", 23, 23, name="Cauldron")
    w.spawn = (2, 25)
    # sunken ruin
    w.disk(38, 12, 4, "stone")
    w.ruin(35, 9, 41, 15, decay=0.45)
    w.place("grave", 38, 12, text="The bog keeps what it takes.", hook="mystery")
    w.place("chest", 36, 14, contains="potion,note", locked="yes", hook="mystery")
    w.place("key", 8, 40, hidden="yes", opens="chest@36,14", hook="mystery")
    # creatures
    for (x, y) in ((14, 14), (30, 40), (40, 22)):
        w.place("slime", x, y, behavior="ooze", hook="threat")
    for (x, y) in ((10, 30), (35, 35)):
        w.place("duck", x, y, behavior="swim")
    w.place("snake", 18, 8, behavior="lurk", hook="threat")
    for (x, y) in ((28, 16), (12, 36)):
        w.place("ghost", x, y, name="Will-o'-wisp", behavior="lure", hook="mystery")
    w.place("flower", 44, 44, name="Moonbloom", hook="garden")
    w.note("Patchy wetland: boardwalks vs wading (should be slow). Needs movement cost per terrain, 'lure' AI for wisps,")
    w.note("item crafting at the cauldron, locks on chests (key -> container).")
    return w


WORLDS = [w01_crossroads, w02_river_valley, w03_archipelago, w04_walled_town, w05_desert_canyon,
          w06_tundra_lodge, w07_volcanic_forge, w08_labyrinth, w09_forest_groves, w10_swamp]


def main():
    os.makedirs(OUT, exist_ok=True)
    report = []
    for i, fn in enumerate(WORLDS, 1):
        w = fn()
        sx, sy = w.spawn
        assert w.walkable(sx, sy), f"{fn.__name__}: spawn not walkable"
        slug = fn.__name__.split("_", 1)[1]
        path = os.path.join(OUT, f"{i:02d}_{slug}.txt")
        w.write(path)
        reach = w.reachable()
        unreachable = [(t, x, y) for (x, y), (t, p) in w.ents.items()
                       if not any((x + dx, y + dy) in reach for dx in (-1, 0, 1) for dy in (-1, 0, 1))]
        hooks = {}
        for (t, p) in w.ents.values():
            if "hook" in p:
                hooks[p["hook"]] = hooks.get(p["hook"], 0) + 1
        walk = sum(1 for y in range(H) for x in range(W) if w.walkable(x, y))
        report.append((i, slug, w, len(w.ents), hooks, len(reach), walk, unreachable))
        print(f"{i:02d} {slug:16s} entities={len(w.ents):3d} reachable={len(reach):4d}/{walk:4d} hooks={hooks}"
              + (f"  UNREACHABLE: {unreachable}" if unreachable else ""))
    return report


if __name__ == "__main__":
    main()
