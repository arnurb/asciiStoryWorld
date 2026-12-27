"""
worldlib.py — free-form world authoring library (dev tool, Python 3, stdlib only).

Used to hand-design example worlds WITHOUT being limited to the in-game
editing tools. It still reads the game's authoritative legend
(`build/asciigame --dump-legend --json`), so every glyph, layer and
allowed_on rule matches the engine exactly, and it writes standard REGION
documents (docs/REGION_FORMAT.md) that load in the editor / play mode.

The primitives here (noise fields, rivers, paths, mazes, buildings, rings,
masked scatter, ...) are a catalogue of what autonomous generation needs.
"""
import json
import math
import os
import random
import subprocess
from collections import deque

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W = H = 50


def load_legend():
    exe = os.path.join(ROOT, "build", "asciigame")
    out = subprocess.run([exe, "--dump-legend", "--json"], capture_output=True, text=True, check=True).stdout
    return json.loads(out)


LEGEND = load_legend()
TER = {t["id"]: t for t in LEGEND["terrain"]}
ENT = {e["type"]: e for e in LEGEND["entities"]}


def layer(tid):
    return TER[tid]["layer"]


class World:
    def __init__(self, name, biome, description, ground="dirt", seed=1):
        self.name, self.biome, self.description = name, biome, description
        self.rng = random.Random(seed)
        self.seed = seed
        self.base = [[ground] * W for _ in range(H)]
        self.cover = [[None] * W for _ in range(H)]
        self.feat = [[None] * W for _ in range(H)]
        self.ents = {}  # (x, y) -> (type, props dict)
        self.spawn = (W // 2, H // 2)
        self.notes = []  # designer notes (systems implied, gaps)

    # ---------------------------------------------------------------- rules
    @staticmethod
    def inb(x, y):
        return 0 <= x < W and 0 <= y < H

    def cover_ok(self, c, b):
        return c is None or b in TER[c]["allowed_on"]

    def feat_ok(self, f, b, c):
        if f is None:
            return True
        a = TER[f]["allowed_on"]
        return b in a and (c is None or c in a)

    def fix(self, x, y):
        if not self.cover_ok(self.cover[y][x], self.base[y][x]):
            self.cover[y][x] = None
        if not self.feat_ok(self.feat[y][x], self.base[y][x], self.cover[y][x]):
            self.feat[y][x] = None

    def set(self, x, y, tid):
        """Paint one tile on the layer implied by tid (None-safe). Returns
        False if a cover/feature is not allowed there. 'none_cover' /
        'none_feature' clear a layer."""
        if not self.inb(x, y):
            return False
        if tid == "none_cover":
            self.cover[y][x] = None
            self.fix(x, y)
            return True
        if tid == "none_feature":
            self.feat[y][x] = None
            return True
        L = layer(tid)
        if L == "base":
            self.base[y][x] = tid
            self.fix(x, y)
            return True
        if L == "cover":
            if not self.cover_ok(tid, self.base[y][x]):
                return False
            self.cover[y][x] = tid
            self.fix(x, y)
            return True
        if not self.feat_ok(tid, self.base[y][x], self.cover[y][x]):
            return False
        self.feat[y][x] = tid
        return True

    def get(self, x, y):
        return self.base[y][x], self.cover[y][x], self.feat[y][x]

    def has(self, x, y, tid):
        return self.inb(x, y) and tid in self.get(x, y)

    # ------------------------------------------------------------ shapes
    def rect(self, x0, y0, x1, y1, tid):
        for y in range(min(y0, y1), max(y0, y1) + 1):
            for x in range(min(x0, x1), max(x0, x1) + 1):
                self.set(x, y, tid)

    def frame(self, x0, y0, x1, y1, tid):
        for x in range(x0, x1 + 1):
            self.set(x, y0, tid)
            self.set(x, y1, tid)
        for y in range(y0, y1 + 1):
            self.set(x0, y, tid)
            self.set(x1, y, tid)

    def disk(self, cx, cy, r, tid, jitter=0.0):
        for y in range(int(cy - r - 2), int(cy + r + 3)):
            for x in range(int(cx - r - 2), int(cx + r + 3)):
                d = math.hypot(x - cx, y - cy)
                if d <= r + (self.rng.uniform(-jitter, jitter) if jitter else 0):
                    self.set(x, y, tid)

    def ring(self, cx, cy, r, tid, gaps=()):
        for i in range(int(2 * math.pi * r * 1.5)):
            a = i / (r * 1.5)
            x, y = round(cx + r * math.cos(a)), round(cy + r * math.sin(a))
            if (x, y) not in gaps:
                self.set(x, y, tid)

    def line(self, x0, y0, x1, y1, tid, width=1):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x = round(x0 + (x1 - x0) * i / n)
            y = round(y0 + (y1 - y0) * i / n)
            for dy in range(-(width // 2), width - width // 2):
                for dx in range(-(width // 2), width - width // 2):
                    self.set(x + dx, y + dy, tid)

    def path(self, pts, tid, width=1, wobble=0):
        """Polyline through waypoints with optional random lateral wobble."""
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = max(abs(x1 - x0), abs(y1 - y0), 1)
            off = 0.0
            for i in range(n + 1):
                if wobble:
                    off = max(-wobble, min(wobble, off + self.rng.uniform(-0.6, 0.6)))
                x = x0 + (x1 - x0) * i / n
                y = y0 + (y1 - y0) * i / n
                if abs(x1 - x0) >= abs(y1 - y0):
                    y += off
                else:
                    x += off
                xi, yi = round(x), round(y)
                for dy in range(-(width // 2), width - width // 2):
                    for dx in range(-(width // 2), width - width // 2):
                        self.set(xi + dx, yi + dy, tid)

    def river(self, start, end, width=3, wobble=4, banks="sand", bank_width=1):
        """Meandering river: water core, optional sandy banks."""
        pts = [start]
        segs = 6
        for i in range(1, segs):
            t = i / segs
            pts.append((start[0] + (end[0] - start[0]) * t + self.rng.uniform(-wobble, wobble),
                        start[1] + (end[1] - start[1]) * t + self.rng.uniform(-wobble, wobble)))
        pts.append(end)
        pts = [(round(a), round(b)) for a, b in pts]
        if banks:
            self.path(pts, banks, width + 2 * bank_width)
        self.path(pts, "water", width)
        return pts

    # ------------------------------------------------------------ noise
    def noise(self, scale=10.0, octaves=3, seed=None):
        """Fractal value noise in [0,1] as a 50x50 list."""
        r = random.Random(self.seed * 7919 + (seed or 0))
        lat = {}

        def lv(ix, iy, o):
            k = (ix, iy, o)
            if k not in lat:
                lat[k] = r.random()
            return lat[k]

        def smooth(t):
            return t * t * (3 - 2 * t)

        out = [[0.0] * W for _ in range(H)]
        for y in range(H):
            for x in range(W):
                tot, amp, norm, f = 0.0, 1.0, 0.0, 1.0 / scale
                for o in range(octaves):
                    fx, fy = x * f, y * f
                    ix, iy = int(math.floor(fx)), int(math.floor(fy))
                    tx, ty = smooth(fx - ix), smooth(fy - iy)
                    a = lv(ix, iy, o) + (lv(ix + 1, iy, o) - lv(ix, iy, o)) * tx
                    b = lv(ix, iy + 1, o) + (lv(ix + 1, iy + 1, o) - lv(ix, iy + 1, o)) * tx
                    tot += amp * (a + (b - a) * ty)
                    norm += amp
                    amp *= 0.5
                    f *= 2
                out[y][x] = tot / norm
        # stretch to [0,1]
        lo = min(min(r_) for r_ in out)
        hi = max(max(r_) for r_ in out)
        return [[(v - lo) / (hi - lo + 1e-9) for v in row] for row in out]

    def bands(self, field, spec, where=None):
        """spec: [(threshold, tid), ...] ascending; tile gets the first tid
        whose threshold >= value."""
        for y in range(H):
            for x in range(W):
                if where and not where(x, y):
                    continue
                v = field[y][x]
                for th, tid in spec:
                    if v <= th:
                        if tid:
                            self.set(x, y, tid)
                        break

    def scatter(self, tid, prob, where=None, field=None, lo=0.0, hi=1.0):
        n = 0
        for y in range(H):
            for x in range(W):
                if where and not where(x, y):
                    continue
                if field and not (lo <= field[y][x] <= hi):
                    continue
                if self.rng.random() < prob and self.set(x, y, tid):
                    n += 1
        return n

    # ------------------------------------------------------------ structures
    def building(self, x0, y0, x1, y1, wall="wood_wall", floor="floor", doors=(), clear=True):
        """Rectangular building: walls on the frame, floor inside, doors."""
        if clear:
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    self.feat[y][x] = None
                    self.ents.pop((x, y), None)
        self.rect(x0, y0, x1, y1, floor)
        self.frame(x0, y0, x1, y1, wall)
        for d in doors:
            dx, dy = d[0], d[1]
            kind = d[2] if len(d) > 2 else "door"
            self.feat[dy][dx] = None
            self.set(dx, dy, kind)

    def ruin(self, x0, y0, x1, y1, decay=0.35, wall="stone_wall"):
        """Broken rectangular walls: some wall tiles missing or turned to stones."""
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if x in (x0, x1) or y in (y0, y1):
                    r = self.rng.random()
                    if r > decay:
                        self.set(x, y, wall)
                    elif r > decay / 2:
                        self.set(x, y, "stones")

    def maze(self, x0, y0, cw, ch, cell=3, wall="stone_wall", floor=None, braid=0.1):
        """Recursive-backtracker maze of cw x ch cells; corridors are cell-1
        wide. braid knocks out extra interior walls to create loops.
        Returns the centre of every cell (for placing things in dead ends)."""
        gw, gh = cw * cell + 1, ch * cell + 1
        walls = [[True] * gw for _ in range(gh)]

        def open_cell(cx, cy):
            for j in range(1, cell):
                for i in range(1, cell):
                    walls[cy * cell + j][cx * cell + i] = False

        seen = [[False] * cw for _ in range(ch)]
        stack = [(0, 0)]
        seen[0][0] = True
        open_cell(0, 0)
        while stack:
            cx, cy = stack[-1]
            nb = [(cx + dx, cy + dy, dx, dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))
                  if 0 <= cx + dx < cw and 0 <= cy + dy < ch and not seen[cy + dy][cx + dx]]
            if not nb:
                stack.pop()
                continue
            nx, ny, dx, dy = self.rng.choice(nb)
            seen[ny][nx] = True
            open_cell(nx, ny)
            for k in range(1, cell):  # open the shared wall
                if dx:
                    walls[cy * cell + k][max(cx, nx) * cell] = False
                else:
                    walls[max(cy, ny) * cell][cx * cell + k] = False
            stack.append((nx, ny))
        for j in range(1, gh - 1):
            for i in range(1, gw - 1):
                on_grid = (i % cell == 0) != (j % cell == 0)  # wall segment, not a pillar
                if walls[j][i] and on_grid and self.rng.random() < braid:
                    walls[j][i] = False
        for j in range(gh):
            for i in range(gw):
                x, y = x0 + i, y0 + j
                if not self.inb(x, y):
                    continue
                if floor:
                    self.set(x, y, floor)
                if walls[j][i]:
                    self.set(x, y, wall)
                elif self.feat[y][x] == wall:
                    self.feat[y][x] = None
        return [(x0 + c * cell + cell // 2, y0 + r * cell + cell // 2) for r in range(ch) for c in range(cw)]

    # ------------------------------------------------------------ entities
    def place(self, etype, x, y, **props):
        assert etype in ENT, etype
        self.ents[(x, y)] = (etype, props)

    def clear_feature(self, x, y):
        self.feat[y][x] = None

    def note(self, text):
        self.notes.append(text)

    # ------------------------------------------------------------ analysis
    def walkable(self, x, y, doors_open=True):
        b, c, f = self.get(x, y)
        ok = TER[b]["walkable"]
        if c:
            ok = ok and TER[c]["walkable"]
        if f:
            ft = TER[f]
            if f in ("door", "gate") and doors_open:
                return True
            ok = True if ft["spans_water"] else ok and ft["walkable"]
        return ok

    def reachable(self):
        """Tiles reachable from spawn (closed doors/gates open; locked doors and
        blocking entities stop movement)."""
        sx, sy = self.spawn
        seen = {(sx, sy)}
        q = deque([(sx, sy)])
        while q:
            x, y = q.popleft()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                nx, ny = x + dx, y + dy
                if not self.inb(nx, ny) or (nx, ny) in seen or not self.walkable(nx, ny):
                    continue
                e = self.ents.get((nx, ny))
                seen.add((nx, ny))
                if e and ENT[e[0]]["blocks"]:
                    continue  # can stand next to it, not walk through it
                q.append((nx, ny))
        return seen

    # ------------------------------------------------------------ output
    def write(self, path):
        def q(v):
            return '"' + str(v).replace("\\", "\\\\").replace('"', '\\"').replace("\n", " ") + '"'

        g = lambda tid: TER[tid]["glyph"]
        lines = ["REGION v1", f"name: {self.name}", f"biome: {self.biome}", f"description: {self.description}",
                 f"spawn: {self.spawn[0]} {self.spawn[1]}", "base:"]
        lines += ["".join(g(self.base[y][x]) for x in range(W)) for y in range(H)]
        lines.append("cover:")
        lines += ["".join(g(self.cover[y][x]) if self.cover[y][x] else " " for x in range(W)).rstrip() for y in range(H)]
        lines.append("features:")
        lines += ["".join(g(self.feat[y][x]) if self.feat[y][x] else " " for x in range(W)).rstrip() for y in range(H)]
        lines.append("entities:")
        for (x, y), (t, props) in sorted(self.ents.items(), key=lambda kv: (kv[0][1], kv[0][0])):
            extra = "".join(f" {k}={q(v)}" for k, v in props.items())
            lines.append(f"{ENT[t]['glyph']} {x} {y} type={t}{extra}")
        lines.append("end")
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
