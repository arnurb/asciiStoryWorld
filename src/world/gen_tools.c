#include "gen_tools.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../core/util.h"
#include "registry.h"

#define IMIN(a, b) ((a) < (b) ? (a) : (b))
#define SDL_MIN_I(a, b) ((a) < (b) ? (a) : (b))
#define SDL_MAX_I(a, b) ((a) > (b) ? (a) : (b))
#define IMAX(a, b) ((a) > (b) ? (a) : (b))

static float frand(uint32_t *s) { return (float)(rng_next(s) % 1000000u) / 1000000.0f; }
static int irand(uint32_t *s, int lo, int hi) { return hi <= lo ? lo : lo + (int)(rng_next(s) % (uint32_t)(hi - lo + 1)); }
static uint32_t seed_init(uint32_t seed) { return seed * 2654435761u + 0x9E3779B9u; }

static void order_rect(int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 > *x1) { int t = *x0; *x0 = *x1; *x1 = t; }
    if (*y0 > *y1) { int t = *y0; *y0 = *y1; *y1 = t; }
}

static bool blocks_move(const Region *r, int x, int y) { return !region_walkable(r, x, y); }

/* ======================================================================= fields */
static float g_field[GEN_MAX_FIELDS][REGION_H][REGION_W];
static char g_field_name[GEN_MAX_FIELDS][16];
static int g_n_fields = 0;

int gen_field_find(const char *name)
{
    for (int i = 0; i < g_n_fields; i++)
        if (strcmp(g_field_name[i], name) == 0) return i;
    return -1;
}

float gen_field_at(int f, int x, int y)
{
    return (f >= 0 && f < g_n_fields && region_in_bounds(x, y)) ? g_field[f][y][x] : 0.0f;
}

int gen_field(const char *name, float scale, int octaves, uint32_t seed)
{
    int f = gen_field_find(name);
    if (f < 0) {
        if (g_n_fields >= GEN_MAX_FIELDS) return -1;
        f = g_n_fields++;
        str_copy(g_field_name[f], sizeof g_field_name[f], name);
    }
    Perlin p;
    perlin_init(&p, seed);
    if (scale < 1) scale = 1;
    float lo = 1e9f, hi = -1e9f;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            float v = perlin_fbm(&p, (float)x / scale, (float)y / scale, octaves < 1 ? 1 : octaves, 0.5f);
            g_field[f][y][x] = v;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) g_field[f][y][x] = (g_field[f][y][x] - lo) / (hi - lo + 1e-6f);
    return f;
}

/* ======================================================================= filters */
void gen_filter_init(GenFilter *f)
{
    memset(f, 0, sizeof *f);
    f->field = -1;
    f->lo = 0.0f;
    f->hi = 1.0f;
}

bool gen_filter_match(const Region *r, const GenFilter *f, int x, int y)
{
    if (!f) return true;
    if (f->shape == 1 && (x < f->x0 || x > f->x1 || y < f->y0 || y > f->y1)) return false;
    if (f->shape == 2 && (x - f->cx) * (x - f->cx) + (y - f->cy) * (y - f->cy) > f->r * f->r) return false;
    if (f->n_on) {
        bool ok = false;
        for (int i = 0; i < f->n_on && !ok; i++) {
            int t = f->on[i];
            ok = r->base[y][x] == t || r->cover[y][x] == t || r->feature[y][x] == t;
        }
        if (!ok) return false;
    }
    if (f->field >= 0) {
        float v = g_field[f->field][y][x];
        if (v < f->lo || v > f->hi) return false;
    }
    return true;
}

EditResult gen_bands(Region *r, int field, const float *th, const int *types, int n, const GenFilter *flt)
{
    if (field < 0 || field >= g_n_fields || n < 1) return EDIT_ERR_BAD_ARG;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            if (!gen_filter_match(r, flt, x, y)) continue;
            float v = g_field[field][y][x];
            if (flt->fade > 0 && flt->shape != 0) {
                float d = 1e9f;
                if (flt->shape == 1) {
                    if (flt->x0 > 0) d = fminf(d, (float)(x - flt->x0));
                    if (flt->y0 > 0) d = fminf(d, (float)(y - flt->y0));
                    if (flt->x1 < REGION_W - 1) d = fminf(d, (float)(flt->x1 - x));
                    if (flt->y1 < REGION_H - 1) d = fminf(d, (float)(flt->y1 - y));
                } else {
                    d = (float)flt->r - hypotf((float)(x - flt->cx), (float)(y - flt->cy));
                }
                if (d < (float)flt->fade) v -= (1.0f - fmaxf(d, 0.0f) / (float)flt->fade) * 0.6f;
            }
            for (int i = 0; i < n; i++)
                if (v <= th[i] || i == n - 1) {
                    if (types[i] != GEN_KEEP) edit_put(r, x, y, types[i]);
                    break;
                }
        }
    return EDIT_OK;
}

EditResult gen_scatter(Region *r, int type, bool is_entity, float prob, const GenFilter *flt, int spacing, int max,
                       uint32_t seed, int *placed)
{
    uint32_t s = seed_init(seed);
    int n = 0;
    static int order[REGION_W * REGION_H];
    for (int i = 0; i < REGION_W * REGION_H; i++) order[i] = i;
    for (int i = REGION_W * REGION_H - 1; i > 0; i--) {
        int j = (int)(rng_next(&s) % (uint32_t)(i + 1));
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int k = 0; k < REGION_W * REGION_H && (max <= 0 || n < max); k++) {
        int x = order[k] % REGION_W, y = order[k] / REGION_W;
        if (!gen_filter_match(r, flt, x, y) || frand(&s) >= prob) continue;
        if (spacing > 0) { /* nothing of the same type within spacing (square) */
            bool near = false;
            for (int dy = -spacing; dy <= spacing && !near; dy++)
                for (int dx = -spacing; dx <= spacing && !near; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (!region_in_bounds(nx, ny) || (!dx && !dy)) continue;
                    if (is_entity) {
                        int e = region_entity_at(r, nx, ny);
                        near = e >= 0 && r->entities[e].type == type;
                    } else {
                        near = r->base[ny][nx] == type || r->cover[ny][nx] == type || r->feature[ny][nx] == type;
                    }
                }
            if (near) continue;
        }
        if (is_entity) {
            if (region_entity_at(r, x, y) >= 0 || !region_walkable(r, x, y)) continue;
            if (edit_place_entity(r, type, x, y, NULL) == EDIT_OK) n++;
        } else if (edit_put(r, x, y, type)) {
            n++;
        }
    }
    if (placed) *placed = n;
    return EDIT_OK;
}

/* ======================================================================= linear */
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

static bool is_liquid(int t) { return t == TER_WATER || t == TER_DEEP_WATER || t == TER_LAVA; }

static bool is_wallish(int f);

static bool route_blocked(const Region *r, int x, int y)
{
    int f = r->feature[y][x];
    if (f != TERRAIN_NONE && (TERRAIN_DEFS[f].flags & T_DOOR)) return false;
    return is_liquid(r->base[y][x]) || is_wallish(f) || !region_walkable(r, x, y);
}

/* Straight line a->b clear of obstacles (checked at quarter-tile steps)? */
static bool line_clear(const Region *r, int ax, int ay, int bx, int by)
{
    int steps = 4 * SDL_MAX_I(abs(bx - ax), abs(by - ay));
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
                    int bank, int bank_width, uint32_t seed)
{
    return gen_path_ex(r, pts, n, type, width, wobble, clear, wear, bank, bank_width, false, seed);
}

EditResult gen_path_ex(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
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
        int segs = SDL_MAX_I(1, (int)(hypotf(bx - ax, by - ay) / 6.0f));
        static float px[REGION_W * REGION_H], py[REGION_W * REGION_H];
        int m = 0;
        if (routed) { /* follow a route around obstacles instead of a straight line */
            static int rx[REGION_W * REGION_H], ry[REGION_W * REGION_H];
            int rn = route(r, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], rx, ry, REGION_W * REGION_H);
            for (int k = 0; k < rn; k++) { px[k] = (float)rx[k]; py[k] = (float)ry[k]; }
            m = rn;
        }
        if (m < 2) m = meander(ax, ay, bx, by, SDL_MIN_I(segs, 60), (float)wobble, &s, px, py);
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
        gen_path(r, pts, 2, type, width, wobble, true, true, -1, 0, rng_next(&s)); /* wear: a trail shows on grass */
    }
    return EDIT_OK;
}

/* ======================================================================= shapes */
EditResult gen_blob(Region *r, int cx, int cy, int radius, int type, float jitter, uint32_t seed)
{
    uint32_t s = seed_init(seed);
    float k[12];
    for (int i = 0; i < 12; i++) k[i] = (frand(&s) * 2 - 1) * jitter;
    int lim = radius * 2 + 2;
    for (int y = cy - lim; y <= cy + lim; y++)
        for (int x = cx - lim; x <= cx + lim; x++) {
            if (!region_in_bounds(x, y)) continue;
            float dx = (float)(x - cx), dy = (float)(y - cy);
            float a = (atan2f(dy, dx) + 3.14159265f) / (2 * 3.14159265f) * 12.0f;
            int i0 = (int)a % 12, i1 = (i0 + 1) % 12;
            float f = a - floorf(a);
            float rr = radius * (1 + k[i0] * (1 - f) + k[i1] * f);
            if (dx * dx + dy * dy <= rr * rr + 0.25f) edit_put(r, x, y, type);
        }
    return EDIT_OK;
}

EditResult gen_ring(Region *r, int cx, int cy, int radius, int type, int gaps, uint32_t seed)
{
    static int px[1024], py[1024];
    int n = 0;
    /* collect the outline in angular order: sample angles densely, dedupe */
    int steps = IMAX(8, (int)(radius * 8));
    for (int i = 0; i < steps && n < 1024; i++) {
        float a = (float)i / steps * 2 * 3.14159265f;
        int x = cx + (int)lroundf(radius * cosf(a)), y = cy + (int)lroundf(radius * sinf(a));
        if (n && px[n - 1] == x && py[n - 1] == y) continue;
        if (n && px[0] == x && py[0] == y) continue;
        px[n] = x;
        py[n] = y;
        n++;
    }
    uint32_t s = seed_init(seed);
    int rot = n ? irand(&s, 0, n - 1) : 0;
    for (int i = 0; i < n; i++) {
        bool gap = false;
        for (int g = 0; g < gaps && !gap; g++) {
            int at = (rot + g * n / IMAX(gaps, 1)) % n;
            gap = (i == at) || (radius > 4 && i == (at + 1) % n);
        }
        if (!gap && region_in_bounds(px[i], py[i])) edit_put(r, px[i], py[i], type);
    }
    return EDIT_OK;
}

/* Put a barrier tile, but never across a road (cobblestone / gravel / bridge):
 * there a fence becomes a gate, a wall an open doorway, a hedge or cliff a gap. */
static void put_barrier(Region *r, int x, int y, int type)
{
    int c = r->cover[y][x];
    bool road = c == TER_COBBLESTONE || c == TER_GRAVEL || r->feature[y][x] == TER_BRIDGE;
    if (road && terrain_layer(type) == LAYER_FEATURE) {
        switch (type) {
        case TER_FENCE: edit_put(r, x, y, TER_GATE); return;
        case TER_STONE_WALL: case TER_WOOD_WALL: case TER_BRICK_WALL: case TER_PLASTER_WALL: case TER_SANDSTONE_WALL:
            edit_put(r, x, y, TER_DOOR_OPEN); return;
        case TER_HEDGE: case TER_CLIFF: case TER_ROCK_WALL: case TER_BOULDER: return;
        default: break;
        }
    }
    edit_put(r, x, y, type);
}

EditResult gen_frame(Region *r, int x0, int y0, int x1, int y1, int type)
{
    order_rect(&x0, &y0, &x1, &y1);
    for (int x = x0; x <= x1; x++) {
        if (region_in_bounds(x, y0)) put_barrier(r, x, y0, type);
        if (region_in_bounds(x, y1)) put_barrier(r, x, y1, type);
    }
    for (int y = y0 + 1; y < y1; y++) {
        if (region_in_bounds(x0, y)) put_barrier(r, x0, y, type);
        if (region_in_bounds(x1, y)) put_barrier(r, x1, y, type);
    }
    return EDIT_OK;
}

/* Area membership for outlining: liquids count as one area (a pool with a
 * deep centre is one pool); otherwise every layer must match. */
static bool same_area(const Region *r, int x, int y, int b, int c, int f)
{
    if (is_liquid(b)) return is_liquid(r->base[y][x]);
    return r->base[y][x] == b && r->cover[y][x] == c && r->feature[y][x] == f;
}

EditResult gen_outline(Region *r, int x, int y, int type, int mode)
{
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    static bool in[REGION_H][REGION_W];
    static int16_t st[REGION_W * REGION_H][2];
    memset(in, 0, sizeof in);
    int b = r->base[y][x], c = r->cover[y][x], f = r->feature[y][x], top = 0;
    st[top][0] = (int16_t)x; st[top][1] = (int16_t)y; top++;
    in[y][x] = true;
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    while (top) {
        top--;
        int px = st[top][0], py = st[top][1];
        for (int i = 0; i < 4; i++) {
            int nx = px + D[i][0], ny = py + D[i][1];
            if (!region_in_bounds(nx, ny) || in[ny][nx] || !same_area(r, nx, ny, b, c, f)) continue;
            in[ny][nx] = true;
            st[top][0] = (int16_t)nx; st[top][1] = (int16_t)ny; top++;
        }
    }
    static bool inner[REGION_H][REGION_W], outer[REGION_H][REGION_W];
    memset(inner, 0, sizeof inner);
    memset(outer, 0, sizeof outer);
    int n_inner = 0, inner_ok = 0;
    for (int yy = 0; yy < REGION_H; yy++)
        for (int xx = 0; xx < REGION_W; xx++) {
            if (!in[yy][xx]) continue;
            for (int i = 0; i < 4; i++) {
                int nx = xx + D[i][0], ny = yy + D[i][1];
                if (region_in_bounds(nx, ny) && in[ny][nx]) continue;
                if (!inner[yy][xx]) { inner[yy][xx] = true; n_inner++; }
                if (region_in_bounds(nx, ny)) outer[ny][nx] = true;
            }
        }
    if (mode == 2) { /* auto: the inner edge, unless the material can't stand there (walls on water...) */
        int nb = r->base[y][x], nc = r->cover[y][x];
        (void)nb; (void)nc;
        for (int yy = 0; yy < REGION_H; yy++)
            for (int xx = 0; xx < REGION_W; xx++)
                if (inner[yy][xx]) {
                    int L = terrain_layer(type);
                    bool ok = L == LAYER_BASE || (L == LAYER_COVER ? terrain_cover_allowed(type, r->base[yy][xx])
                                                                  : terrain_feature_allowed(type, r->base[yy][xx], r->cover[yy][xx]));
                    inner_ok += ok;
                }
        mode = inner_ok * 2 >= n_inner ? 0 : 1;
    }
    for (int yy = 0; yy < REGION_H; yy++)
        for (int xx = 0; xx < REGION_W; xx++)
            if (mode == 0 ? inner[yy][xx] : outer[yy][xx]) put_barrier(r, xx, yy, type);
    return EDIT_OK;
}

/* ======================================================================= structures */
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

static bool is_wallish(int f)
{
    switch (f) {
    case TER_STONE_WALL: case TER_WOOD_WALL: case TER_STONE_WALL_BROKEN: case TER_WOOD_WALL_BROKEN: case TER_STONE_WINDOW: case TER_WOOD_WINDOW: case TER_STAINED_WINDOW:
    case TER_CLIFF: case TER_ROCK_WALL: case TER_FENCE: case TER_HEDGE: case TER_BRICK_WALL: case TER_BRICK_WINDOW:
    case TER_PLASTER_WALL: case TER_PLASTER_WINDOW: case TER_SANDSTONE_WALL: case TER_SANDSTONE_WINDOW:
        return true;
    default:
        return false;
    }
}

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
        int sx = x0 + SDL_MAX_I(4, (w * 5) / 9), sy = y0 + SDL_MAX_I(4, (h * 4) / 9); /* arms >= 4 wide: room inside */
        switch (rot) {
        case 0: RECT(x0, y0, x1, sy); RECT(x0, y0, sx, y1); break;
        case 1: RECT(x0, y0, x1, sy); RECT(x1 - (sx - x0), y0, x1, y1); break;
        case 2: RECT(x0, y1 - (sy - y0), x1, y1); RECT(x0, y0, sx, y1); break;
        default: RECT(x0, y1 - (sy - y0), x1, y1); RECT(x1 - (sx - x0), y0, x1, y1); break;
        }
    } else if (strcmp(preset, "T") == 0) {
        int t = SDL_MAX_I(4, h * 4 / 9), a = SDL_MAX_I(2, w / 5);
        if (rot % 2 == 0) { RECT(x0, rot ? y1 - t : y0, x1, rot ? y1 : y0 + t); RECT(xm - a, y0, xm + a, y1); }
        else { int tt = SDL_MAX_I(4, w * 4 / 9), aa = SDL_MAX_I(2, h / 5);
               RECT(rot == 1 ? x0 : x1 - tt, y0, rot == 1 ? x0 + tt : x1, y1); RECT(x0, ym - aa, x1, ym + aa); }
    } else if (strcmp(preset, "U") == 0) {
        int t = SDL_MAX_I(4, SDL_MIN_I(w, h) / 3);
        RECT(x0, y0, x0 + t, y1); RECT(x1 - t, y0, x1, y1);
        if (rot % 2) RECT(x0, y0, x1, y0 + t); else RECT(x0, y1 - t, x1, y1);
    } else if (strcmp(preset, "cross") == 0) {
        int a = SDL_MAX_I(2, w / 5), b = SDL_MAX_I(2, h / 5);
        RECT(x0, ym - b, x1, ym + b); RECT(xm - a, y0, xm + a, y1);
    } else if (strcmp(preset, "round") == 0) {
        out[(*n)++] = (GenShape){ 1, 0, 0, 0, 0, xm, ym, SDL_MIN_I(w, h) / 2 };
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
                bool hit = g->kind == 0 ? (x >= SDL_MIN_I(g->x0, g->x1) && x <= SDL_MAX_I(g->x0, g->x1) &&
                                           y >= SDL_MIN_I(g->y0, g->y1) && y <= SDL_MAX_I(g->y0, g->y1))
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

EditResult gen_building_shapes(Region *r, const GenShape *shapes, int n, int wall, int floor, DoorSide door,
                               bool locked, int windows, uint32_t seed, int *door_x, int *door_y)
{
    return gen_building_ex(r, shapes, n, wall, floor, door, locked, windows, -1, true, seed, door_x, door_y);
}

EditResult gen_building_ex(Region *r, const GenShape *shapes, int n, int wall, int floor, DoorSide door, bool locked,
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

EditResult gen_building(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, DoorSide door, bool locked,
                        int windows, uint32_t seed, int *door_x, int *door_y)
{
    GenShape sh = { 0, x0, y0, x1, y1, 0, 0, 0 };
    return gen_building_ex(r, &sh, 1, wall, floor, door, locked, windows, -1, true, seed, door_x, door_y);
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

/* ---- dressing (decoration placement) ------------------------------------------ */
static bool near_door(const Region *r, int x, int y)
{
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int i = 0; i < 4; i++) {
        int nx = x + D[i][0], ny = y + D[i][1];
        if (!region_in_bounds(nx, ny)) continue;
        int f = r->feature[ny][nx];
        if (f != TERRAIN_NONE && (TERRAIN_DEFS[f].flags & T_DOOR)) return true;
    }
    return false;
}

static int wall_neighbours(const Region *r, int x, int y)
{
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    int n = 0;
    for (int i = 0; i < 4; i++) {
        int nx = x + D[i][0], ny = y + D[i][1];
        if (region_in_bounds(nx, ny) && is_wallish(r->feature[ny][nx])) n++;
    }
    return n;
}

static bool free_tile(const Region *r, int x, int y)
{
    return region_in_bounds(x, y) && region_passable(r, x, y) && region_entity_at(r, x, y) < 0 && !near_door(r, x, y) &&
           !(x == r->spawn_x && y == r->spawn_y);
}

/* Is the free floor inside the rectangle still one connected area? */
static bool room_connected(const Region *r, int x0, int y0, int x1, int y1)
{
    static bool seen[REGION_H][REGION_W];
    static int16_t q[REGION_W * REGION_H][2];
    int total = 0, qh = 0, qt = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            seen[y][x] = false;
            if (region_passable(r, x, y)) {
                if (!total) { q[qt][0] = (int16_t)x; q[qt][1] = (int16_t)y; qt++; seen[y][x] = true; }
                total++;
            }
        }
    while (qh < qt) {
        int x = q[qh][0], y = q[qh][1];
        qh++;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int i = 0; i < 4; i++) {
            int nx = x + D[i][0], ny = y + D[i][1];
            if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || !region_in_bounds(nx, ny) || seen[ny][nx] || !region_passable(r, nx, ny))
                continue;
            seen[ny][nx] = true;
            q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
        }
    }
    return qt == total;
}

/* Every object in the area still has a free tile beside it (so it can be reached). */
static bool objects_reachable(const Region *r, int x0, int y0, int x1, int y1)
{
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        if (e->x < x0 - 1 || e->x > x1 + 1 || e->y < y0 - 1 || e->y > y1 + 1) continue;
        if (!(ENTITY_DEFS[e->type].flags & E_BLOCKS)) continue;
        bool ok = false;
        for (int k = 0; k < 4 && !ok; k++) {
            int nx = e->x + D[k][0], ny = e->y + D[k][1];
            ok = region_in_bounds(nx, ny) && region_passable(r, nx, ny);
        }
        if (!ok) return false;
    }
    return true;
}

DressWhere gen_dress_where_parse(const char *s)
{
    if (!s || !*s || strcmp(s, "any") == 0) return DRESS_ANY;
    if (strcmp(s, "wall") == 0) return DRESS_WALL;
    if (strcmp(s, "center") == 0 || strcmp(s, "centre") == 0) return DRESS_CENTER;
    if (strcmp(s, "corner") == 0) return DRESS_CORNER;
    if (strcmp(s, "near") == 0) return DRESS_NEAR;
    if (strcmp(s, "rows") == 0) return DRESS_ROWS;
    return (DressWhere)-1;
}

EditResult gen_dress(Region *r, int x0, int y0, int x1, int y1, const DressItem *items, int n, uint32_t seed, int *placed)
{
    gen_last_error[0] = '\0';
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int total = 0, prev_type = -1;
    for (int i = 0; i < n; i++) {
        const DressItem *it = &items[i];
        int got = 0;
        if (it->where == DRESS_ROWS) { /* aligned rows across the room, every other line, a centre aisle */
            int cx = (x0 + x1) / 2;
            for (int y = y0 + 1; y <= y1 - 1 && got < it->count; y += 2)
                for (int x = x0 + 1; x <= x1 - 1 && got < it->count; x++) {
                    if (x == cx || (((x1 - x0) % 2) && x == cx + 1)) continue;
                    if (!free_tile(r, x, y)) continue;
                    if (edit_place_entity(r, it->type, x, y, NULL) != EDIT_OK) continue;
                    if ((ENTITY_DEFS[it->type].flags & E_BLOCKS) && (!room_connected(r, x0, y0, x1, y1) || !objects_reachable(r, x0, y0, x1, y1))) {
                        edit_remove_entity_at(r, x, y);
                        continue;
                    }
                    got++;
                }
        }
        for (int tries = 0; it->where != DRESS_ROWS && got < it->count && tries < (it->where == DRESS_NEAR ? 3000 : 300); tries++) {
            int x = irand(&s, x0, x1), y = irand(&s, y0, y1);
            if (!free_tile(r, x, y)) continue;
            int wn = wall_neighbours(r, x, y);
            bool ok = true;
            switch (it->where) {
            case DRESS_WALL: ok = wn >= 1; break;
            case DRESS_CENTER: ok = wn == 0; break;
            case DRESS_CORNER: ok = wn >= 2; break;
            case DRESS_NEAR: {
                ok = false;
                int want = it->near_type >= 0 ? it->near_type : prev_type;
                for (int k = 0; k < 4 && !ok; k++) {
                    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                    int e = region_in_bounds(x + D[k][0], y + D[k][1]) ? region_entity_at(r, x + D[k][0], y + D[k][1]) : -1;
                    ok = e >= 0 && (want < 0 || r->entities[e].type == want);
                }
                break;
            }
            case DRESS_ANY: case DRESS_ROWS: break;
            }
            if (!ok) continue;
            if (edit_place_entity(r, it->type, x, y, NULL) != EDIT_OK) continue;
            if ((ENTITY_DEFS[it->type].flags & E_BLOCKS) &&
                (!room_connected(r, x0, y0, x1, y1) || !objects_reachable(r, x0, y0, x1, y1))) {
                edit_remove_entity_at(r, x, y); /* never cut the room in two or box an object in */
                continue;
            }
            got++;
        }
        total += got;
        prev_type = it->type;
        if (got < it->count && !gen_last_error[0])
            snprintf(gen_last_error, sizeof gen_last_error, "placed %d of %d %s (no room / no free %s spot)", got,
                     it->count, ENTITY_DEFS[it->type].id,
                     it->where == DRESS_WALL ? "wall" : it->where == DRESS_CENTER ? "centre" : it->where == DRESS_CORNER ? "corner" :
                     it->where == DRESS_NEAR ? "adjacent" : it->where == DRESS_ROWS ? "row" : "free");
    }
    if (placed) *placed = total;
    return EDIT_OK;
}

/* ---- mirror ------------------------------------------------------------------- */
EditResult gen_mirror(Region *r, int x0, int y0, int x1, int y1, char axis)
{
    order_rect(&x0, &y0, &x1, &y1);
    x0 = SDL_MAX_I(x0, 0); y0 = SDL_MAX_I(y0, 0); x1 = SDL_MIN_I(x1, REGION_W - 1); y1 = SDL_MIN_I(y1, REGION_H - 1);
    for (int pass = 0; pass < 2; pass++) {
        bool mx = pass == 0 && (axis == 'x' || axis == 'b'), my = pass == 1 && (axis == 'y' || axis == 'b');
        if (!mx && !my) continue;
        /* drop entities in the target half, then copy tiles and entities from the source half */
        for (int i = r->n_entities - 1; i >= 0; i--) {
            const Entity *e = &r->entities[i];
            if (e->x < x0 || e->x > x1 || e->y < y0 || e->y > y1) continue;
            if ((mx && e->x > (x0 + x1) / 2 + ((x1 - x0) % 2 == 0 ? 0 : 0)) && e->x > x0 + (x1 - x0) / 2) edit_remove_entity_at(r, e->x, e->y);
            else if (my && e->y > y0 + (y1 - y0) / 2) edit_remove_entity_at(r, e->x, e->y);
        }
        int n0 = r->n_entities;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                int tx = mx ? x1 - (x - x0) : x, ty = my ? y1 - (y - y0) : y;
                bool source = mx ? x < tx : y < ty;
                if (!source) continue;
                r->base[ty][tx] = r->base[y][x];
                r->cover[ty][tx] = r->cover[y][x];
                r->feature[ty][tx] = r->feature[y][x];
            }
        for (int i = 0; i < n0; i++) {
            Entity e = r->entities[i];
            if (e.x < x0 || e.x > x1 || e.y < y0 || e.y > y1) continue;
            int tx = mx ? x1 - (e.x - x0) : e.x, ty = my ? y1 - (e.y - y0) : e.y;
            if ((mx && e.x < tx) || (my && e.y < ty)) edit_place_entity(r, e.type, tx, ty, e.props);
        }
    }
    return EDIT_OK;
}

/* ---- connect: make every walkable area reachable ------------------------------------ */
/* A fixed object (furniture, barrel, statue ...) stands here and blocks.
 * NPCs and creatures are not counted: they move. */
static bool static_blocker(const Region *r, int x, int y)
{
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        if (e->x == x && e->y == y && (ENTITY_DEFS[e->type].flags & E_BLOCKS) &&
            (ENTITY_DEFS[e->type].cls == EC_FEATURE || ENTITY_DEFS[e->type].cls == EC_ITEM))
            return true;
    }
    return false;
}

/* Passable for area analysis: walkable terrain without a fixed object, or any
 * door/gate (locked doors count: an intentionally locked area is still "connected"). */
static bool area_pass(const Region *r, int x, int y)
{
    int f = r->feature[y][x];
    if (f != TERRAIN_NONE && (TERRAIN_DEFS[f].flags & T_DOOR)) return true;
    return region_walkable(r, x, y) && !static_blocker(r, x, y);
}

/* Cost to break through a tile (or -1: never). */
static int breach_cost(const Region *r, int x, int y)
{
    if (area_pass(r, x, y)) return 1;
    int f = r->feature[y][x], b = r->base[y][x];
    if (region_walkable(r, x, y)) return 3; /* only an object in the way: move it */
    if (f == TER_FENCE || f == TER_HEDGE) return 5;
    if (is_wallish(f) && f != TER_CLIFF && f != TER_ROCK_WALL) return 6;
    if (f == TER_CLIFF || f == TER_ROCK_WALL) return 12;
    if (b == TER_DEEP_WATER) return 9;
    if (b == TER_LAVA) return 14;
    if (f != TERRAIN_NONE) return 4; /* other blocking features */
    return 20;
}

static void breach(Region *r, int x, int y)
{
    if (area_pass(r, x, y)) return;
    while (static_blocker(r, x, y)) {
        int e = region_entity_at(r, x, y);
        if (e < 0) break;
        edit_remove_entity_at(r, x, y);
    }
    if (area_pass(r, x, y)) return;
    int f = r->feature[y][x], b = r->base[y][x];
    if (f == TER_FENCE) { r->feature[y][x] = TERRAIN_NONE; edit_put(r, x, y, TER_GATE); return; }
    if (f == TER_HEDGE || f == TER_CLIFF || f == TER_ROCK_WALL || f == TER_STONE_WALL_BROKEN || f == TER_WOOD_WALL_BROKEN) {
        r->feature[y][x] = TERRAIN_NONE;
        if (f == TER_STONE_WALL_BROKEN || f == TER_WOOD_WALL_BROKEN) edit_put(r, x, y, TER_RUBBLE);
        return;
    }
    if (is_wallish(f)) { r->feature[y][x] = TERRAIN_NONE; edit_put(r, x, y, TER_DOOR); return; }
    if (b == TER_DEEP_WATER || b == TER_LAVA) { r->feature[y][x] = TERRAIN_NONE; edit_put(r, x, y, TER_BRIDGE); return; }
    r->feature[y][x] = TERRAIN_NONE;
}

/* Keep the ground in front of and behind every door clear: natural features
   within 2 tiles and blocking objects right at the door are removed. */
static int clear_door_fronts(Region *r)
{
    int breaches = 0;
    /* keep the ground in front of and behind every door clear: no trees,
     * bushes or boulders within 2 tiles on the open sides */
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            int f = r->feature[y][x];
            if (f == TERRAIN_NONE || !(TERRAIN_DEFS[f].flags & T_DOOR)) continue;
            static const int D2[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (int k = 0; k < 4; k++)
                for (int step = 1; step <= 2; step++) {
                    int nx = x + D2[k][0] * step, ny = y + D2[k][1] * step;
                    if (!region_in_bounds(nx, ny)) break;
                    int nf = r->feature[ny][nx];
                    if (is_wallish(nf) || (nf != TERRAIN_NONE && (TERRAIN_DEFS[nf].flags & T_DOOR))) break;
                    if (nf != TERRAIN_NONE && (TERRAIN_DEFS[nf].flags & T_SCATTER)) { r->feature[ny][nx] = TERRAIN_NONE; breaches++; }
                }
        }
    /* clear blocking entities that stand right in front of or behind a door */
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            int f = r->feature[y][x];
            if (f == TERRAIN_NONE || !(TERRAIN_DEFS[f].flags & T_DOOR)) continue;
            static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (int k = 0; k < 4; k++) {
                int nx = x + D[k][0], ny = y + D[k][1];
                if (!region_in_bounds(nx, ny) || is_wallish(r->feature[ny][nx])) continue;
                int e = region_entity_at(r, nx, ny);
                if (e >= 0 && (ENTITY_DEFS[r->entities[e].type].flags & E_BLOCKS) && ENTITY_DEFS[r->entities[e].type].cls == EC_FEATURE) {
                    edit_remove_entity_at(r, nx, ny);
                    breaches++;
                }
            }
        }
    return breaches;
}

int gen_connect(Region *r, int min_area)
{
    static int comp[REGION_H][REGION_W];
    static int16_t q[REGION_W * REGION_H][2];
    static int dist[REGION_H][REGION_W], prev[REGION_H][REGION_W];
    int breaches = 0;
    if (min_area < 1) min_area = 1;
    breaches += clear_door_fronts(r);
    for (int round = 0; round < 64; round++) {
        /* label areas (4-connected) */
        int nc = 0, main = -1;
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) comp[y][x] = -1;
        int size[2600];
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) {
                if (comp[y][x] >= 0 || !area_pass(r, x, y)) continue;
                int qh = 0, qt = 0, c = nc++;
                q[qt][0] = (int16_t)x; q[qt][1] = (int16_t)y; qt++;
                comp[y][x] = c;
                while (qh < qt) {
                    int px = q[qh][0], py = q[qh][1];
                    qh++;
                    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                    for (int k = 0; k < 4; k++) {
                        int nx = px + D[k][0], ny = py + D[k][1];
                        if (!region_in_bounds(nx, ny) || comp[ny][nx] >= 0 || !area_pass(r, nx, ny)) continue;
                        comp[ny][nx] = c;
                        q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
                    }
                }
                size[c] = qt;
            }
        if (region_in_bounds(r->spawn_x, r->spawn_y)) main = comp[r->spawn_y][r->spawn_x];
        if (main < 0) { /* spawn blocked: use the largest area */
            for (int c = 0; c < nc; c++)
                if (main < 0 || size[c] > size[main]) main = c;
        }
        if (main < 0) return breaches;
        /* find the cheapest breach path from the main area to any other sizeable area (Dijkstra, small grid) */
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) { dist[y][x] = 1 << 28; prev[y][x] = -1; }
        static bool done[REGION_H][REGION_W];
        memset(done, 0, sizeof done);
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++)
                if (comp[y][x] == main) dist[y][x] = 0;
        int target = -1;
        for (int it = 0; it < REGION_W * REGION_H; it++) {
            int bx = -1, by = -1, bd = 1 << 28;
            for (int y = 0; y < REGION_H; y++)
                for (int x = 0; x < REGION_W; x++)
                    if (!done[y][x] && dist[y][x] < bd) { bd = dist[y][x]; bx = x; by = y; }
            if (bx < 0) break;
            done[by][bx] = true;
            int c = comp[by][bx];
            if (c >= 0 && c != main && size[c] >= min_area) { target = by * REGION_W + bx; break; }
            static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (int k = 0; k < 4; k++) {
                int nx = bx + D[k][0], ny = by + D[k][1];
                if (!region_in_bounds(nx, ny) || done[ny][nx]) continue;
                int cst = breach_cost(r, nx, ny);
                if (comp[ny][nx] == main) cst = 0;
                if (bd + cst < dist[ny][nx]) { dist[ny][nx] = bd + cst; prev[ny][nx] = by * REGION_W + bx; }
            }
        }
        if (target < 0) return breaches; /* everything sizeable is connected */
        for (int at = target; at >= 0; at = prev[at / REGION_W][at % REGION_W]) {
            int x = at % REGION_W, y = at / REGION_W;
            if (!area_pass(r, x, y)) { breach(r, x, y); breaches++; }
        }
    }
    breaches += clear_door_fronts(r); /* again, for doors made above */
    return breaches;
}

/* ---- ruins -------------------------------------------------------------- */
EditResult gen_ruin(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float decay, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int broken = wall == TER_WOOD_WALL ? TER_WOOD_WALL_BROKEN : TER_STONE_WALL_BROKEN;
    if (floor >= 0)
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (region_in_bounds(x, y) && frand(&s) > decay * 0.6f) edit_put(r, x, y, floor);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            bool edge = x == x0 || x == x1 || y == y0 || y == y1;
            float v = frand(&s);
            if (edge) {
                r->feature[y][x] = TERRAIN_NONE;
                if (v > decay) edit_put(r, x, y, wall);
                else if (v > decay * 0.45f) edit_put(r, x, y, broken);
                else if (v > decay * 0.2f) edit_put(r, x, y, TER_RUBBLE);
            } else if (v < decay * 0.18f) {
                edit_put(r, x, y, TER_RUBBLE);
            }
        }
    return EDIT_OK;
}

/* ---- maze ---------------------------------------------------------------- */
EditResult gen_maze(Region *r, int x0, int y0, int x1, int y1, int cell, int wall, int floor, float braid,
                    DoorSide entrance, uint32_t seed, int *goal_x, int *goal_y, int *ent_x, int *ent_y)
{
    order_rect(&x0, &y0, &x1, &y1);
    if (cell < 2) cell = 2;
    int cw = (x1 - x0) / cell, ch = (y1 - y0) / cell;
    if (cw < 2 || ch < 2 || cw * ch > 1024) return EDIT_ERR_BAD_ARG;
    uint32_t s = seed_init(seed);
    int gw = cw * cell + 1, gh = ch * cell + 1;
    static bool walls[REGION_H + 1][REGION_W + 1];
    static bool seen[64][64];
    static int st[4096][2];
    for (int j = 0; j < gh; j++)
        for (int i = 0; i < gw; i++) walls[j][i] = true;
    memset(seen, 0, sizeof seen);
#define OPEN_CELL(cx, cy)                                                       \
    for (int j_ = 1; j_ < cell; j_++)                                           \
        for (int i_ = 1; i_ < cell; i_++) walls[(cy) * cell + j_][(cx) * cell + i_] = false;
    int top = 0;
    st[top][0] = 0; st[top][1] = 0; top++;
    seen[0][0] = true;
    OPEN_CELL(0, 0);
    while (top) {
        int cx = st[top - 1][0], cy = st[top - 1][1];
        int opts[4][2], no = 0;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int i = 0; i < 4; i++) {
            int nx = cx + D[i][0], ny = cy + D[i][1];
            if (nx >= 0 && ny >= 0 && nx < cw && ny < ch && !seen[ny][nx]) { opts[no][0] = nx; opts[no][1] = ny; no++; }
        }
        if (!no) { top--; continue; }
        int k = irand(&s, 0, no - 1), nx = opts[k][0], ny = opts[k][1];
        seen[ny][nx] = true;
        OPEN_CELL(nx, ny);
        for (int q = 1; q < cell; q++) {
            if (nx != cx) walls[cy * cell + q][IMAX(cx, nx) * cell] = false;
            else walls[IMAX(cy, ny) * cell][cx * cell + q] = false;
        }
        st[top][0] = nx; st[top][1] = ny; top++;
    }
#undef OPEN_CELL
    for (int j = 1; j < gh - 1; j++)
        for (int i = 1; i < gw - 1; i++) {
            bool seg = (i % cell == 0) != (j % cell == 0);
            if (walls[j][i] && seg && frand(&s) < braid) walls[j][i] = false;
        }
    /* goal = centre cell; entrance = border cell farthest from it (BFS over cells) */
    int gcx = cw / 2, gcy = ch / 2;
    static int dist[64][64];
    for (int j = 0; j < ch; j++)
        for (int i = 0; i < cw; i++) dist[j][i] = -1;
    static int q[4096][2];
    int qh = 0, qt = 0;
    q[qt][0] = gcx; q[qt][1] = gcy; qt++;
    dist[gcy][gcx] = 0;
    while (qh < qt) {
        int cx = q[qh][0], cy = q[qh][1];
        qh++;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int i = 0; i < 4; i++) {
            int nx = cx + D[i][0], ny = cy + D[i][1];
            if (nx < 0 || ny < 0 || nx >= cw || ny >= ch || dist[ny][nx] >= 0) continue;
            int wx = D[i][0] ? IMAX(cx, nx) * cell : cx * cell + cell / 2;
            int wy = D[i][0] ? cy * cell + cell / 2 : IMAX(cy, ny) * cell;
            if (walls[wy][wx]) continue;
            dist[ny][nx] = dist[cy][cx] + 1;
            q[qt][0] = nx; q[qt][1] = ny; qt++;
        }
    }
    int best = -1, ex = 0, ey = 0, eside = 0;
    for (int j = 0; j < ch; j++)
        for (int i = 0; i < cw; i++) {
            int sides[4] = { j == 0, j == ch - 1, i == 0, i == cw - 1 }; /* n s w e */
            for (int sd = 0; sd < 4; sd++) {
                if (!sides[sd]) continue;
                DoorSide want = sd == 0 ? DOOR_N : sd == 1 ? DOOR_S : sd == 2 ? DOOR_W : DOOR_E;
                if (entrance != DOOR_AUTO && entrance != want) continue;
                if (dist[j][i] > best) { best = dist[j][i]; ex = i; ey = j; eside = sd; }
            }
        }
    int ox, oy; /* opening on the outer wall */
    if (eside == 0) { ox = ex * cell + cell / 2; oy = 0; }
    else if (eside == 1) { ox = ex * cell + cell / 2; oy = gh - 1; }
    else if (eside == 2) { ox = 0; oy = ey * cell + cell / 2; }
    else { ox = gw - 1; oy = ey * cell + cell / 2; }
    walls[oy][ox] = false;
    for (int j = 0; j < gh; j++)
        for (int i = 0; i < gw; i++) {
            int x = x0 + i, y = y0 + j;
            if (!region_in_bounds(x, y)) continue;
            r->feature[y][x] = TERRAIN_NONE;
            if (floor >= 0) edit_put(r, x, y, floor);
            if (walls[j][i]) edit_put(r, x, y, wall);
        }
    if (goal_x) *goal_x = x0 + gcx * cell + cell / 2;
    if (goal_y) *goal_y = y0 + gcy * cell + cell / 2;
    if (ent_x) *ent_x = x0 + ox;
    if (ent_y) *ent_y = y0 + oy;
    return EDIT_OK;
}

/* ---- caves --------------------------------------------------------------- */
EditResult gen_cave(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float fill, int steps,
                    uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    x0 = IMAX(x0, 0); y0 = IMAX(y0, 0); x1 = IMIN(x1, REGION_W - 1); y1 = IMIN(y1, REGION_H - 1);
    uint32_t s = seed_init(seed);
    static bool m[REGION_H][REGION_W], n2[REGION_H][REGION_W];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            m[y][x] = (x == x0 || y == y0 || x == x1 || y == y1) ? true : frand(&s) < fill;
    for (int it = 0; it < steps; it++) {
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                int c = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || m[ny][nx]) c++;
                    }
                bool edge = x == x0 || y == y0 || x == x1 || y == y1;
                n2[y][x] = edge || c >= 5; /* classic 4-5 rule (count includes the cell) */
            }
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) m[y][x] = n2[y][x];
    }
    /* keep the largest open area */
    static int lab[REGION_H][REGION_W];
    static int16_t st[REGION_W * REGION_H][2];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) lab[y][x] = 0;
    int nl = 0, best = 0, best_n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (m[y][x] || lab[y][x]) continue;
            nl++;
            int top = 0, cnt = 0;
            st[top][0] = (int16_t)x; st[top][1] = (int16_t)y; top++;
            lab[y][x] = nl;
            while (top) {
                top--;
                int px = st[top][0], py = st[top][1];
                cnt++;
                static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int i = 0; i < 4; i++) {
                    int nx = px + D[i][0], ny = py + D[i][1];
                    if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || m[ny][nx] || lab[ny][nx]) continue;
                    lab[ny][nx] = nl;
                    st[top][0] = (int16_t)nx; st[top][1] = (int16_t)ny; top++;
                }
            }
            if (cnt > best_n) { best_n = cnt; best = nl; }
        }
    /* ragged outside: solid rock near the area's edge (and away from the cave)
     * is left as it was, by a smooth random depth of 0-4 tiles, so the rock
     * mass doesn't end in a straight-edged box (edges on the map border stay) */
    static float jag[REGION_H][REGION_W];
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) jag[y][x] = frand(&s);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            bool solid = m[y][x] || lab[y][x] != best;
            if (solid) {
                int d = 1 << 20;
                if (x0 > 0) d = IMIN(d, x - x0);
                if (y0 > 0) d = IMIN(d, y - y0);
                if (x1 < REGION_W - 1) d = IMIN(d, x1 - x);
                if (y1 < REGION_H - 1) d = IMIN(d, y1 - y);
                float t = 0;
                int nt = 0;
                bool near_open = false;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++) {
                        int nx = x + dx, ny = y + dy;
                        if (nx < x0 || ny < y0 || nx > x1 || ny > y1) continue;
                        t += jag[ny][nx]; nt++;
                        if (!m[ny][nx] && lab[ny][nx] == best) near_open = true;
                    }
                t = nt ? t / (float)nt : 0.5f; /* smoothed, ~0.3..0.7 */
                if (!near_open && (float)d < (t - 0.3f) * 10.0f) continue;
            }
            r->feature[y][x] = TERRAIN_NONE;
            if (floor >= 0) edit_put(r, x, y, floor);
            if (solid) edit_put(r, x, y, wall);
        }
    return EDIT_OK;
}

/* ======================================================================= validation */
void gen_validate(const Region *r, ValidateReport *rep)
{
    memset(rep, 0, sizeof *rep);
    static bool reach[REGION_H][REGION_W];
    static int16_t q[REGION_W * REGION_H][2];
    memset(reach, 0, sizeof reach);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) rep->walkable += region_walkable(r, x, y);
    rep->spawn_ok = region_passable(r, r->spawn_x, r->spawn_y);
    int qh = 0, qt = 0;
    if (region_in_bounds(r->spawn_x, r->spawn_y)) {
        q[qt][0] = (int16_t)r->spawn_x; q[qt][1] = (int16_t)r->spawn_y; qt++;
        reach[r->spawn_y][r->spawn_x] = true;
    }
    while (qh < qt) {
        int x = q[qh][0], y = q[qh][1];
        qh++;
        rep->reachable++;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int nx = x + dx, ny = y + dy;
                if (!region_in_bounds(nx, ny) || reach[ny][nx]) continue;
                int f = r->feature[ny][nx];
                bool openable = f == TER_DOOR || f == TER_GATE;
                if (!openable && (!region_walkable(r, nx, ny) || static_blocker(r, nx, ny))) continue;
                reach[ny][nx] = true;
                q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
            }
    }
    /* walkable areas the player can't reach (doors count as passable) */
    static bool seen2[REGION_H][REGION_W];
    memset(seen2, 0, sizeof seen2);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            if (reach[y][x] || seen2[y][x] || !region_walkable(r, x, y) || static_blocker(r, x, y)) continue;
            int qh2 = 0, qt2 = 0;
            q[qt2][0] = (int16_t)x; q[qt2][1] = (int16_t)y; qt2++;
            seen2[y][x] = true;
            while (qh2 < qt2) {
                int px = q[qh2][0], py = q[qh2][1];
                qh2++;
                static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int k = 0; k < 4; k++) {
                    int nx = px + D[k][0], ny = py + D[k][1];
                    if (!region_in_bounds(nx, ny) || seen2[ny][nx] || reach[ny][nx] || !region_walkable(r, nx, ny) ||
                        static_blocker(r, nx, ny)) continue;
                    seen2[ny][nx] = true;
                    q[qt2][0] = (int16_t)nx; q[qt2][1] = (int16_t)ny; qt2++;
                }
            }
            if (qt2 >= 4) {
                if (!rep->unreachable_areas || qt2 > rep->largest_area) {
                    rep->largest_area = qt2;
                    rep->area_x = x;
                    rep->area_y = y;
                }
                rep->unreachable_areas++;
            }
        }
    for (int y = 0; y < REGION_H; y++) /* door fronts blocked by plants/objects */
        for (int x = 0; x < REGION_W; x++) {
            int f = r->feature[y][x];
            if (f == TERRAIN_NONE || !(TERRAIN_DEFS[f].flags & T_DOOR)) continue;
            static const int D3[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (int k = 0; k < 4; k++) {
                int nx = x + D3[k][0], ny = y + D3[k][1];
                if (!region_in_bounds(nx, ny) || is_wallish(r->feature[ny][nx])) continue;
                int nf = r->feature[ny][nx];
                if ((nf != TERRAIN_NONE && (TERRAIN_DEFS[nf].flags & T_SCATTER)) || static_blocker(r, nx, ny)) { rep->blocked_doors++; break; }
            }
        }
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        bool ok = false;
        for (int dy = -1; dy <= 1 && !ok; dy++)
            for (int dx = -1; dx <= 1 && !ok; dx++) {
                int nx = e->x + dx, ny = e->y + dy;
                ok = region_in_bounds(nx, ny) && reach[ny][nx];
            }
        if (!ok) {
            if (!rep->unreachable_entities)
                snprintf(rep->first_unreachable, sizeof rep->first_unreachable, "%s@%d,%d", ENTITY_DEFS[e->type].id,
                         e->x, e->y);
            rep->unreachable_entities++;
        }
    }
}

void gen_validate_text(const Region *r, char *out, size_t cap)
{
    ValidateReport v;
    gen_validate(r, &v);
    char areas[96] = "";
    if (v.unreachable_areas)
        snprintf(areas, sizeof areas, "; %d unreachable areas (largest %d tiles at %d,%d)", v.unreachable_areas,
                 v.largest_area, v.area_x, v.area_y);
    char doors[48] = "";
    if (v.blocked_doors) snprintf(doors, sizeof doors, "; %d door fronts blocked", v.blocked_doors);
    snprintf(out, cap, "spawn %s; reachable %d/%d walkable tiles; %d unreachable entities%s%s%s%s%s",
             v.spawn_ok ? "ok" : "BLOCKED", v.reachable, v.walkable, v.unreachable_entities,
             v.unreachable_entities ? " (first: " : "", v.unreachable_entities ? v.first_unreachable : "",
             v.unreachable_entities ? ")" : "", areas, doors);
}
