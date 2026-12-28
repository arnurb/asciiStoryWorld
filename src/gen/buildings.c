/* buildings.c — Buildings on footprints (shapes, unions), doors, windows, joins, road doorways; partitions. */
#include "gen_internal.h"

DoorSide gen_door_side_parse(const char *s)
{
    if (!s || !*s || strcmp(s, "auto") == 0) return DOOR_AUTO;
    if (strcmp(s, "n") == 0) return DOOR_N;
    if (strcmp(s, "s") == 0) return DOOR_S;
    if (strcmp(s, "e") == 0) return DOOR_E;
    if (strcmp(s, "w") == 0) return DOOR_W;
    if (strcmp(s, "none") == 0) return DOOR_NONE;
    return (DoorSide)-1;
}

char gen_last_error[160];

static bool is_pathlike(const Region *r, int x, int y)
{
    int c = r->cover[y][x];
    return c == TER_COBBLESTONE || c == TER_GRAVEL || c == TER_STONE_FLOOR || r->feature[y][x] == TER_BRIDGE ||
           (r->base[y][x] == TER_DIRT && c == TERRAIN_NONE && r->feature[y][x] == TERRAIN_NONE);
}

/* Score a door candidate at (x,y) facing outward (nx,ny); higher is better. */
static float door_score(const Region *r, int x, int y, int nx, int ny, int x0, int y0, int x1, int y1)
{
    int ox = x + nx, oy = y + ny, ix = x - nx, iy = y - ny;
    if (!region_in_bounds(ox, oy)) return -1000;
    if (region_in_bounds(ix, iy) && is_wallish(r->feature[iy][ix])) return -900; /* would open into an inner wall */
    float sc = 0;
    if (blocks_move(r, ox, oy) || is_wallish(r->feature[oy][ox])) sc -= 200;
    for (int k = 1; k <= 3; k++) { /* open space in front of the door */
        int tx = x + nx * k, ty = y + ny * k;
        if (!region_in_bounds(tx, ty)) { sc -= 15; break; }
        if (is_wallish(r->feature[ty][tx]) || blocks_move(r, tx, ty)) { sc -= 60.0f / k; break; }
        sc += 4;
    }
    for (int k = 1; k <= 6; k++) { /* a path or road nearby in front */
        int tx = x + nx * k, ty = y + ny * k;
        if (!region_in_bounds(tx, ty)) break;
        if (is_pathlike(r, tx, ty)) { sc += 30 - 4 * k; break; }
    }
    float cx = (x0 + x1) / 2.0f, cy = (y0 + y1) / 2.0f; /* face the map centre a little */
    float dx = REGION_W / 2.0f - cx, dy = REGION_H / 2.0f - cy, d = hypotf(dx, dy) + 1e-3f;
    sc += 8.0f * (nx * dx + ny * dy) / d;
    float mid = (nx != 0) ? fabsf(y - cy) : fabsf(x - cx); /* prefer the middle of the wall */
    sc -= mid * 0.8f;
    return sc;
}

static int window_for(int wall)
{
    switch (wall) {
    case TER_WOOD_WALL: return TER_WOOD_WINDOW;
    case TER_BRICK_WALL: return TER_BRICK_WINDOW;
    case TER_PLASTER_WALL: return TER_PLASTER_WINDOW;
    case TER_SANDSTONE_WALL: return TER_SANDSTONE_WINDOW;
    case TER_STONE_WALL: return TER_STONE_WINDOW;
    default: return -1; /* hedges, fences ... have no windows */
    }
}

static void clear_mask_area(Region *r, bool in[REGION_H][REGION_W])
{
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            if (!in[y][x]) continue;
            r->feature[y][x] = TERRAIN_NONE;
            while (region_entity_at(r, x, y) >= 0) edit_remove_entity_at(r, x, y);
        }
}

/* ---- footprints ------------------------------------------------------------ */
void gen_shape_preset(GenShape *out, int *n, int x0, int y0, int x1, int y1, const char *preset, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int w = x1 - x0, h = y1 - y0, xm = x0 + w / 2, ym = y0 + h / 2;
    int rot = irand(&s, 0, 3);
    *n = 0;
#define RECT(a, b, c, d) out[(*n)++] = (GenShape){ 0, a, b, c, d, 0, 0, 0 }
    if (strcmp(preset, "L") == 0) {
        int sx = x0 + IMAX(4, (w * 5) / 9), sy = y0 + IMAX(4, (h * 4) / 9); /* arms >= 4 wide: room inside */
        switch (rot) {
        case 0: RECT(x0, y0, x1, sy); RECT(x0, y0, sx, y1); break;
        case 1: RECT(x0, y0, x1, sy); RECT(x1 - (sx - x0), y0, x1, y1); break;
        case 2: RECT(x0, y1 - (sy - y0), x1, y1); RECT(x0, y0, sx, y1); break;
        default: RECT(x0, y1 - (sy - y0), x1, y1); RECT(x1 - (sx - x0), y0, x1, y1); break;
        }
    } else if (strcmp(preset, "T") == 0) {
        int t = IMAX(4, h * 4 / 9), a = IMAX(2, w / 5);
        if (rot % 2 == 0) { RECT(x0, rot ? y1 - t : y0, x1, rot ? y1 : y0 + t); RECT(xm - a, y0, xm + a, y1); }
        else { int tt = IMAX(4, w * 4 / 9), aa = IMAX(2, h / 5);
               RECT(rot == 1 ? x0 : x1 - tt, y0, rot == 1 ? x0 + tt : x1, y1); RECT(x0, ym - aa, x1, ym + aa); }
    } else if (strcmp(preset, "U") == 0) {
        int t = IMAX(4, IMIN(w, h) / 3);
        RECT(x0, y0, x0 + t, y1); RECT(x1 - t, y0, x1, y1);
        if (rot % 2) RECT(x0, y0, x1, y0 + t); else RECT(x0, y1 - t, x1, y1);
    } else if (strcmp(preset, "cross") == 0) {
        int a = IMAX(2, w / 5), b = IMAX(2, h / 5);
        RECT(x0, ym - b, x1, ym + b); RECT(xm - a, y0, xm + a, y1);
    } else if (strcmp(preset, "round") == 0) {
        out[(*n)++] = (GenShape){ 1, 0, 0, 0, 0, xm, ym, IMIN(w, h) / 2 };
    } else {
        RECT(x0, y0, x1, y1);
    }
#undef RECT
}

static void shape_mask(const GenShape *sh, int n, bool in[REGION_H][REGION_W], int *bx0, int *by0, int *bx1, int *by1)
{
    memset(in, 0, sizeof(bool) * REGION_H * REGION_W);
    *bx0 = REGION_W; *by0 = REGION_H; *bx1 = -1; *by1 = -1;
    for (int i = 0; i < n; i++)
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) {
                const GenShape *g = &sh[i];
                bool hit = g->kind == 0 ? (x >= IMIN(g->x0, g->x1) && x <= IMAX(g->x0, g->x1) &&
                                           y >= IMIN(g->y0, g->y1) && y <= IMAX(g->y0, g->y1))
                                        : ((x - g->cx) * (x - g->cx) + (y - g->cy) * (y - g->cy) <= g->r * g->r + g->r);
                if (!hit) continue;
                in[y][x] = true;
                if (x < *bx0) *bx0 = x;
                if (y < *by0) *by0 = y;
                if (x > *bx1) *bx1 = x;
                if (y > *by1) *by1 = y;
            }
}

static bool mask_at(bool in[REGION_H][REGION_W], int x, int y) { return region_in_bounds(x, y) && in[y][x]; }

static bool near_door_any(const Region *r, int x, int y)
{
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int i = 0; i < 4; i++) {
        int nx = x + D[i][0], ny = y + D[i][1];
        if (region_in_bounds(nx, ny) && r->feature[ny][nx] != TERRAIN_NONE && (TERRAIN_DEFS[r->feature[ny][nx]].flags & T_DOOR))
            return true;
    }
    return false;
}

static bool indoor_floor(int c)
{
    return c == TER_FLOOR || c == TER_STONE_FLOOR || c == TER_CARPET || c == TER_BRICK_FLOOR || c == TER_TILE_FLOOR ||
           c == TER_SANDSTONE_FLOOR || c == TER_STRAW;
}

/* Wall tile (x,y) facing outward (nx,ny) where a road arrives from outside and
 * leaves again through the opposite wall. */
static bool road_crossing(bool in[REGION_H][REGION_W], bool per[REGION_H][REGION_W], bool pathy[REGION_H][REGION_W],
                          int x, int y, int nx, int ny)
{
    if (!mask_at(in, x, y) || !per[y][x] || !pathy[y][x]) return false;
    if (mask_at(in, x + nx, y + ny) || !region_in_bounds(x + nx, y + ny) || !pathy[y + ny][x + nx]) return false;
    int cx = x - nx, cy = y - ny;
    if (!mask_at(in, cx, cy) || per[cy][cx]) return false;
    while (mask_at(in, cx, cy) && !per[cy][cx]) { cx -= nx; cy -= ny; }
    if (!mask_at(in, cx, cy) || !pathy[cy][cx]) return false;
    int ox = cx - nx, oy = cy - ny;
    return region_in_bounds(ox, oy) && !mask_at(in, ox, oy) && pathy[oy][ox];
}

EditResult gen_building(Region *r, const GenShape *shapes, int n, int wall, int floor, DoorSide door, bool locked,
                        int windows, int window_type, bool join, uint32_t seed, int *door_x, int *door_y)
{
    static bool in[REGION_H][REGION_W], per[REGION_H][REGION_W], pathy[REGION_H][REGION_W];
    int bx0, by0, bx1, by1;
    shape_mask(shapes, n, in, &bx0, &by0, &bx1, &by1);
    if (bx1 < 0) return EDIT_ERR_BOUNDS;
    for (int y = 0; y < REGION_H; y++) /* remember where paths ran before we build over them */
        for (int x = 0; x < REGION_W; x++) pathy[y][x] = is_pathlike(r, x, y) && r->cover[y][x] != TERRAIN_NONE;
    uint32_t s = seed_init(seed);
    gen_last_error[0] = '\0';
    /* perimeter = footprint tiles touching the outside (8-neighbourhood -> closed corners) */
    int interior = 0;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            per[y][x] = false;
            if (!in[y][x]) continue;
            for (int dy = -1; dy <= 1 && !per[y][x]; dy++)
                for (int dx = -1; dx <= 1 && !per[y][x]; dx++)
                    if (!mask_at(in, x + dx, y + dy)) per[y][x] = true;
            interior += !per[y][x];
        }
    if (!interior) return EDIT_ERR_BAD_ARG;
    clear_mask_area(r, in);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++)
            if (in[y][x] && floor >= 0) edit_put(r, x, y, floor);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++)
            if (per[y][x] && !edit_put(r, x, y, wall) && !gen_last_error[0])
                snprintf(gen_last_error, sizeof gen_last_error,
                         "a wall could not stand at %d,%d (%s): move or shrink the footprint", x, y,
                         TERRAIN_DEFS[region_surface(r, x, y)].id);
    /* door: perimeter tile with interior on one side, outside on the opposite side */
    static const struct { DoorSide sd; int nx, ny; } SIDES[4] = { { DOOR_N, 0, -1 }, { DOOR_S, 0, 1 }, { DOOR_W, -1, 0 }, { DOOR_E, 1, 0 } };
    float best = -1e9f;
    int dx = -1, dy = -1;
    if (door != DOOR_NONE)
        for (int y = by0; y <= by1; y++)
            for (int x = bx0; x <= bx1; x++) {
                if (!per[y][x]) continue;
                for (int k = 0; k < 4; k++) {
                    if (door != DOOR_AUTO && door != SIDES[k].sd) continue;
                    int nx = SIDES[k].nx, ny = SIDES[k].ny;
                    if (mask_at(in, x + nx, y + ny) || !mask_at(in, x - nx, y - ny) || per[y - ny][x - nx]) continue;
                    float sc = door_score(r, x, y, nx, ny, bx0, by0, bx1, by1) + frand(&s) * 0.5f;
                    if (sc > best) { best = sc; dx = x; dy = y; }
                }
            }
    if (dx >= 0) {
        r->feature[dy][dx] = TERRAIN_NONE;
        edit_put(r, dx, dy, locked ? TER_DOOR_LOCKED : TER_DOOR);
    }
    /* a road that crosses the footprint keeps going: open one doorway in the
     * middle of each place where it meets a wall (gatehouses you can pass through) */
    for (int y = by0; y <= by1; y++)
        for (int x = bx0; x <= bx1; x++) {
            if (!per[y][x] || (x == dx && y == dy)) continue;
            for (int k = 0; k < 4; k++) {
                int nx = SIDES[k].nx, ny = SIDES[k].ny, tx = ny ? 1 : 0, ty = nx ? 1 : 0;
                if (!road_crossing(in, per, pathy, x, y, nx, ny)) continue;
                int lo = 0, hi = 0;
                while (road_crossing(in, per, pathy, x - tx * (lo + 1), y - ty * (lo + 1), nx, ny)) lo++;
                while (road_crossing(in, per, pathy, x + tx * (hi + 1), y + ty * (hi + 1), nx, ny)) hi++;
                if (lo != (lo + hi) / 2) continue;
                r->feature[y][x] = TERRAIN_NONE;
                edit_put(r, x, y, TER_DOOR_OPEN);
            }
        }
    /* join: one door through each wall shared with a neighbouring indoor room */
    if (join) {
        static int lab[REGION_H][REGION_W];
        static int16_t q[REGION_W * REGION_H][2];
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) lab[y][x] = 0;
        int nl = 0;
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) {
                if (lab[y][x] || in[y][x] || !indoor_floor(r->cover[y][x]) || !region_walkable(r, x, y)) continue;
                nl++;
                int qh = 0, qt = 0;
                q[qt][0] = (int16_t)x; q[qt][1] = (int16_t)y; qt++;
                lab[y][x] = nl;
                while (qh < qt) {
                    int px = q[qh][0], py = q[qh][1];
                    qh++;
                    for (int k = 0; k < 4; k++) {
                        int nx = px + SIDES[k].nx, ny = py + SIDES[k].ny;
                        if (!region_in_bounds(nx, ny) || lab[ny][nx] || in[ny][nx] || !indoor_floor(r->cover[ny][nx]) ||
                            !region_walkable(r, nx, ny)) continue;
                        lab[ny][nx] = nl;
                        q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
                    }
                }
            }
        for (int l = 1; l <= nl && l < 64; l++) {
            int cx[256], cy[256], cdx[256], cdy[256], nc = 0;
            for (int y = by0; y <= by1; y++)
                for (int x = bx0; x <= bx1; x++) {
                    if (!per[y][x] || r->feature[y][x] != wall) continue;
                    for (int k = 0; k < 4 && nc < 256; k++) {
                        int nx = SIDES[k].nx, ny = SIDES[k].ny;
                        if (!mask_at(in, x - nx, y - ny) || per[y - ny][x - nx]) continue; /* our interior behind */
                        int ox = x + nx, oy = y + ny;
                        if (!region_in_bounds(ox, oy)) continue;
                        if (lab[oy][ox] == l) { cx[nc] = x; cy[nc] = y; cdx[nc] = -1; cdy[nc] = -1; nc++; }
                        else if (is_wallish(r->feature[oy][ox]) && region_in_bounds(ox + nx, oy + ny) && lab[oy + ny][ox + nx] == l) {
                            cx[nc] = x; cy[nc] = y; cdx[nc] = ox; cdy[nc] = oy; nc++; /* double wall: open both */
                        }
                    }
                }
            if (!nc) continue;
            int pick = nc / 2;
            r->feature[cy[pick]][cx[pick]] = TERRAIN_NONE;
            edit_put(r, cx[pick], cy[pick], TER_DOOR);
            if (cdx[pick] >= 0) { r->feature[cdy[pick]][cdx[pick]] = TERRAIN_NONE; edit_put(r, cdx[pick], cdy[pick], TER_DOOR_OPEN); }
        }
    }
    /* windows: straight wall runs facing outside, not next to the door or each other */
    int win = window_type >= 0 ? window_type : window_for(wall);
    for (int tries = 0; win >= 0 && windows > 0 && tries < 400; tries++) {
        int x = irand(&s, bx0, bx1), y = irand(&s, by0, by1);
        if (!per[y][x] || r->feature[y][x] != wall || abs(x - dx) + abs(y - dy) <= 1 || near_door_any(r, x, y)) continue;
        bool horiz = mask_at(per, x - 1, y) && mask_at(per, x + 1, y);
        bool vert = mask_at(per, x, y - 1) && mask_at(per, x, y + 1);
        if (horiz == vert) continue; /* corners and junctions */
        bool open_out = horiz ? (!mask_at(in, x, y - 1) || !mask_at(in, x, y + 1)) : (!mask_at(in, x - 1, y) || !mask_at(in, x + 1, y));
        bool near = false;
        for (int k = -1; k <= 1; k += 2)
            near |= (region_in_bounds(x + k, y) && r->feature[y][x + k] == win) || (region_in_bounds(x, y + k) && r->feature[y + k][x] == win);
        if (!open_out || near) continue;
        r->feature[y][x] = TERRAIN_NONE;
        edit_put(r, x, y, win);
        windows--;
    }
    if (door_x) *door_x = dx;
    if (door_y) *door_y = dy;
    return gen_last_error[0] ? EDIT_ERR_CONSTRAINT : EDIT_OK;
}

/* ---- partitions --------------------------------------------------------------- */
EditResult gen_partition(Region *r, int x0, int y0, int x1, int y1, int wall, int doors, uint32_t seed)
{
    uint32_t s = seed_init(seed);
    static int px[128], py[128];
    int n = 0;
    /* 4-connected line so the wall has no diagonal leaks */
    int x = x0, y = y0, dxs = x1 > x0 ? 1 : -1, dys = y1 > y0 ? 1 : -1;
    int ax = abs(x1 - x0), ay = abs(y1 - y0), err = ax - ay;
    while (n < 128) {
        px[n] = x; py[n] = y; n++;
        if (x == x1 && y == y1) break;
        if (2 * err > -ay) { err -= ay; x += dxs; }
        else { err += ax; y += dys; }
    }
    for (int i = 0; i < n; i++)
        if (region_in_bounds(px[i], py[i]) && !is_wallish(r->feature[py[i]][px[i]])) {
            while (region_entity_at(r, px[i], py[i]) >= 0) edit_remove_entity_at(r, px[i], py[i]);
            r->feature[py[i]][px[i]] = TERRAIN_NONE;
            edit_put(r, px[i], py[i], wall);
        }
    for (int d = 0; d < doors; d++) { /* a door where both sides are open floor */
        int cand[128], nc = 0;
        for (int i = 1; i + 1 < n; i++) {
            int cx = px[i], cy = py[i];
            if (!region_in_bounds(cx, cy) || r->feature[cy][cx] != wall) continue;
            bool lr = region_in_bounds(cx - 1, cy) && region_in_bounds(cx + 1, cy) && region_walkable(r, cx - 1, cy) &&
                      region_walkable(r, cx + 1, cy) && !is_wallish(r->feature[cy][cx - 1]) && !is_wallish(r->feature[cy][cx + 1]);
            bool ud = region_in_bounds(cx, cy - 1) && region_in_bounds(cx, cy + 1) && region_walkable(r, cx, cy - 1) &&
                      region_walkable(r, cx, cy + 1) && !is_wallish(r->feature[cy - 1][cx]) && !is_wallish(r->feature[cy + 1][cx]);
            if (lr != ud) cand[nc++] = i;
        }
        if (!nc) break;
        int i = cand[irand(&s, 0, nc - 1)];
        r->feature[py[i]][px[i]] = TERRAIN_NONE;
        edit_put(r, px[i], py[i], TER_DOOR);
    }
    return EDIT_OK;
}
