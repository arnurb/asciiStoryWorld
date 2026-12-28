/* paths.c — Paths (roads, trails, rivers) with optional routing around obstacles, and map-edge exits. */
#include "gen_internal.h"

/* Stamp a filled circle of radius rad (in tiles) into a mask. */
static void mask_disk(bool m[REGION_H][REGION_W], float cx, float cy, float rad)
{
    for (int y = (int)floorf(cy - rad); y <= (int)ceilf(cy + rad); y++)
        for (int x = (int)floorf(cx - rad); x <= (int)ceilf(cx + rad); x++)
            if (region_in_bounds(x, y) && (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad + 0.25f) m[y][x] = true;
}

/* Jittered polyline from a to b through `segs` segments; returns point count. */
static int meander(float ax, float ay, float bx, float by, int segs, float wobble, uint32_t *s, float *px, float *py)
{
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy) + 1e-6f;
    float nx = -dy / len, ny = dx / len; /* perpendicular */
    for (int i = 0; i <= segs; i++) {
        float t = (float)i / (float)segs;
        float off = (i == 0 || i == segs) ? 0.0f : (frand(s) * 2 - 1) * wobble;
        px[i] = ax + dx * t + nx * off;
        py[i] = ay + dy * t + ny * off;
    }
    return segs + 1;
}

static bool route_blocked(const Region *r, int x, int y)
{
    int f = r->feature[y][x];
    if (f != TERRAIN_NONE && (TERRAIN_DEFS[f].flags & T_DOOR)) return false;
    return is_liquid(r->base[y][x]) || is_wallish(f) || !region_walkable(r, x, y);
}

/* Straight line a->b clear of obstacles (checked at quarter-tile steps)? */
static bool line_clear(const Region *r, int ax, int ay, int bx, int by)
{
    int steps = 4 * IMAX(abs(bx - ax), abs(by - ay));
    for (int i = 1; i < steps; i++) {
        float t = (float)i / (float)steps;
        int x = (int)lroundf((float)ax + (float)(bx - ax) * t), y = (int)lroundf((float)ay + (float)(by - ay) * t);
        if (route_blocked(r, x, y)) return false;
    }
    return true;
}

/* Route from a to b around obstacles (deep or shallow water, lava, walls,
 * hedges, fences, cliffs, blocking objects): a shortest 4-connected path that
 * stays near the straight line, then pulled taut into straight runs between
 * the corners it has to turn. Writes waypoints into rx/ry; returns the count or 0. */
static int route(const Region *r, int ax, int ay, int bx, int by, int *rx, int *ry, int cap)
{
    static int dist[REGION_H][REGION_W], prevs[REGION_H][REGION_W];
    static bool done[REGION_H][REGION_W];
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    if (!region_in_bounds(ax, ay) || !region_in_bounds(bx, by)) return 0;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) { dist[y][x] = 1 << 28; prevs[y][x] = -1; done[y][x] = false; }
    float lx = (float)(bx - ax), ly = (float)(by - ay), ll = fmaxf(1.0f, hypotf(lx, ly));
    dist[ay][ax] = 0;
    for (;;) {
        int cx = -1, cy = -1, best = 1 << 28;
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++)
                if (!done[y][x] && dist[y][x] < best) { best = dist[y][x]; cx = x; cy = y; }
        if (cx < 0 || (cx == bx && cy == by)) break;
        done[cy][cx] = true;
        for (int k = 0; k < 4; k++) {
            int nx = cx + D[k][0], ny = cy + D[k][1];
            if (!region_in_bounds(nx, ny) || done[ny][nx]) continue;
            if (route_blocked(r, nx, ny) && !(nx == bx && ny == by)) continue;
            float dev = fabsf(((float)(nx - ax)) * ly - ((float)(ny - ay)) * lx) / ll; /* distance from the line */
            int c = best + 10 + (int)(dev * 2.0f);
            if (c < dist[ny][nx]) { dist[ny][nx] = c; prevs[ny][nx] = cy * REGION_W + cx; }
        }
    }
    if (prevs[by][bx] < 0 && !(ax == bx && ay == by)) return 0;
    static int tx[REGION_W * REGION_H], ty[REGION_W * REGION_H];
    int n = 0;
    for (int cur = by * REGION_W + bx; cur >= 0 && n < REGION_W * REGION_H; cur = prevs[cur / REGION_W][cur % REGION_W]) {
        tx[n] = cur % REGION_W; ty[n] = cur / REGION_W; n++;
    }
    /* reverse into start->end order, then string-pull */
    for (int i = 0; i < n / 2; i++) {
        int t = tx[i]; tx[i] = tx[n - 1 - i]; tx[n - 1 - i] = t;
        t = ty[i]; ty[i] = ty[n - 1 - i]; ty[n - 1 - i] = t;
    }
    int m = 0, i = 0;
    rx[m] = tx[0]; ry[m] = ty[0]; m++;
    while (i < n - 1 && m < cap) {
        int j = n - 1;
        while (j > i + 1 && !line_clear(r, tx[i], ty[i], tx[j], ty[j])) j--;
        rx[m] = tx[j]; ry[m] = ty[j]; m++;
        i = j;
    }
    return m;
}

EditResult gen_path(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
                    int bank, int bank_width, bool routed, uint32_t seed)
{
    if (n < 2) return EDIT_ERR_BAD_ARG;
    if (width < 1) width = 1;
    uint32_t s = seed_init(seed);
    static bool core[REGION_H][REGION_W], banks[REGION_H][REGION_W];
    memset(core, 0, sizeof core);
    memset(banks, 0, sizeof banks);
    float rc = width / 2.0f, rb = rc + (bank >= 0 ? bank_width : 0);
    for (int i = 0; i + 1 < n; i++) {
        float ax = (float)pts[2 * i], ay = (float)pts[2 * i + 1], bx = (float)pts[2 * i + 2], by = (float)pts[2 * i + 3];
        int segs = IMAX(1, (int)(hypotf(bx - ax, by - ay) / 6.0f));
        static float px[REGION_W * REGION_H], py[REGION_W * REGION_H];
        int m = 0;
        if (routed) { /* follow a route around obstacles instead of a straight line */
            static int rx[REGION_W * REGION_H], ry[REGION_W * REGION_H];
            int rn = route(r, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], rx, ry, REGION_W * REGION_H);
            for (int k = 0; k < rn; k++) { px[k] = (float)rx[k]; py[k] = (float)ry[k]; }
            m = rn;
        }
        if (m < 2) m = meander(ax, ay, bx, by, IMIN(segs, 60), (float)wobble, &s, px, py);
        for (int k = 0; k + 1 < m; k++) {
            float d = hypotf(px[k + 1] - px[k], py[k + 1] - py[k]);
            int steps = (int)(d * 3) + 1;
            int lx = -999, ly = -999;
            for (int j = 0; j <= steps; j++) {
                float t = (float)j / steps;
                float cx = px[k] + (px[k + 1] - px[k]) * t, cy = py[k] + (py[k + 1] - py[k]) * t;
                if (width == 1) { /* thin line: one tile wide, 4-connected */
                    int x = (int)lroundf(cx), y = (int)lroundf(cy);
                    if (lx != -999 && x != lx && y != ly && region_in_bounds(lx, y)) core[y][lx] = true;
                    if (region_in_bounds(x, y)) core[y][x] = true;
                    lx = x;
                    ly = y;
                } else {
                    mask_disk(core, cx, cy, rc);
                }
                if (bank >= 0) mask_disk(banks, cx, cy, width == 1 ? 0.5f + bank_width : rb);
            }
        }
    }
    bool liquid = is_liquid(type);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            /* roads and trails leave built things alone (walls, doors, fences,
             * indoor floors); only water washes them away */
            int f = r->feature[y][x], c = r->cover[y][x];
            bool natural_f = f == TERRAIN_NONE || (TERRAIN_DEFS[f].flags & T_SCATTER);
            bool natural_c = c == TERRAIN_NONE || (TERRAIN_DEFS[c].flags & T_SCATTER);
            if (core[y][x]) {
                if (!liquid && !natural_f) continue;
                if (clear || liquid) r->feature[y][x] = TERRAIN_NONE; /* water washes away what stood there */
                if (wear && natural_c) { r->cover[y][x] = TERRAIN_NONE; region_fix_tile(r, x, y); }
                if (type >= 0 && (liquid || natural_c || terrain_layer(type) != LAYER_BASE)) edit_put(r, x, y, type);
            } else if (bank >= 0 && banks[y][x] && !is_liquid(r->base[y][x])) {
                if (!natural_f) continue;
                if (clear) r->feature[y][x] = TERRAIN_NONE;
                edit_put(r, x, y, bank);
            }
        }
    return EDIT_OK;
}

EditResult gen_exits(Region *r, const char *sides, int fx, int fy, int type, int width, int wobble, uint32_t seed)
{
    uint32_t s = seed_init(seed);
    for (const char *c = sides; *c; c++) {
        int ex, ey;
        int j = irand(&s, -6, 6);
        switch (*c) {
        case 'n': ex = REGION_W / 2 + j; ey = 0; break;
        case 's': ex = REGION_W / 2 + j; ey = REGION_H - 1; break;
        case 'w': ex = 0; ey = REGION_H / 2 + j; break;
        case 'e': ex = REGION_W - 1; ey = REGION_H / 2 + j; break;
        default: return EDIT_ERR_BAD_ARG;
        }
        int pts[4] = { fx, fy, ex, ey };
        gen_path(r, pts, 2, type, width, wobble, true, true, -1, 0, false, rng_next(&s)); /* wear: a trail shows on grass */
    }
    return EDIT_OK;
}
