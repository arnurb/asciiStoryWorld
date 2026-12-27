#include "gen_tools.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../core/util.h"
#include "registry.h"

#define IMIN(a, b) ((a) < (b) ? (a) : (b))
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

EditResult gen_river(Region *r, int x0, int y0, int x1, int y1, int width, int wobble, int kind, int bank,
                     int bank_width, int crossings, uint32_t seed)
{
    if (!terrain_is_base(kind)) return EDIT_ERR_UNKNOWN_TYPE;
    uint32_t s = seed_init(seed);
    float px[16], py[16];
    int n = meander((float)x0, (float)y0, (float)x1, (float)y1, 6, (float)wobble, &s, px, py);
    static bool core[REGION_H][REGION_W], banks[REGION_H][REGION_W];
    memset(core, 0, sizeof core);
    memset(banks, 0, sizeof banks);
    float rc = width / 2.0f, rb = rc + (bank >= 0 ? bank_width : 0);
    for (int i = 0; i + 1 < n; i++) { /* smooth the polyline with dense samples */
        float d = hypotf(px[i + 1] - px[i], py[i + 1] - py[i]);
        int steps = (int)(d * 2) + 1;
        for (int k = 0; k <= steps; k++) {
            float t = (float)k / steps;
            float cx = px[i] + (px[i + 1] - px[i]) * t, cy = py[i] + (py[i + 1] - py[i]) * t;
            mask_disk(core, cx, cy, rc);
            if (bank >= 0) mask_disk(banks, cx, cy, rb);
        }
    }
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            if (core[y][x]) {
                r->feature[y][x] = TERRAIN_NONE; /* rivers wash away what stood there */
                edit_put(r, x, y, kind);
            } else if (bank >= 0 && banks[y][x] && r->base[y][x] != kind) {
                edit_put(r, x, y, bank);
            }
        }
    /* crossings: perpendicular bridges at evenly spaced points, until land */
    for (int c = 0; c < crossings; c++) {
        float t = (float)(c + 1) / (float)(crossings + 1) * (float)(n - 1);
        int i = IMIN((int)t, n - 2);
        float f = t - (float)i;
        float cx = px[i] + (px[i + 1] - px[i]) * f, cy = py[i] + (py[i + 1] - py[i]) * f;
        float dx = px[i + 1] - px[i], dy = py[i + 1] - py[i], len = hypotf(dx, dy) + 1e-6f;
        float nx = -dy / len, ny = dx / len;
        for (int dir = -1; dir <= 1; dir += 2)
            for (int k = 0; k < REGION_W; k++) {
                int bx = (int)lroundf(cx + nx * k * dir), by = (int)lroundf(cy + ny * k * dir);
                if (!region_in_bounds(bx, by)) break;
                int b = r->base[by][bx];
                if (b != TER_WATER && b != TER_DEEP && b != TER_LAVA) break;
                edit_put(r, bx, by, TER_BRIDGE);
            }
    }
    return EDIT_OK;
}

static void stamp(Region *r, int x, int y, int width, int type, bool clear, bool wear)
{
    for (int dy = -(width / 2); dy < width - width / 2; dy++)
        for (int dx = -(width / 2); dx < width - width / 2; dx++) {
            int tx = x + dx, ty = y + dy;
            if (!region_in_bounds(tx, ty)) continue;
            if (clear) r->feature[ty][tx] = TERRAIN_NONE;
            if (wear) { r->cover[ty][tx] = TERRAIN_NONE; region_fix_tile(r, tx, ty); }
            if (type >= 0) edit_put(r, tx, ty, type);
        }
}

EditResult gen_path(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
                    uint32_t seed)
{
    if (n < 2) return EDIT_ERR_BAD_ARG;
    if (width < 1) width = 1;
    uint32_t s = seed_init(seed);
    float off = 0;
    for (int i = 0; i + 1 < n; i++) {
        int x0 = pts[2 * i], y0 = pts[2 * i + 1], x1 = pts[2 * i + 2], y1 = pts[2 * i + 3];
        int steps = IMAX(abs(x1 - x0), abs(y1 - y0));
        if (steps == 0) steps = 1;
        bool horiz = abs(x1 - x0) >= abs(y1 - y0);
        int lx = -9999, ly = -9999;
        for (int k = 0; k <= steps; k++) {
            if (wobble > 0) {
                off += (frand(&s) * 2 - 1) * 0.6f;
                off = off < -wobble ? -wobble : off > wobble ? wobble : off;
                float taper = (float)IMIN(k, steps - k) / 3.0f; /* arrive exactly at waypoints */
                if (taper < 1) off *= taper;
            }
            float fx = x0 + (x1 - x0) * (float)k / steps, fy = y0 + (y1 - y0) * (float)k / steps;
            if (horiz) fy += off; else fx += off;
            int x = (int)lroundf(fx), y = (int)lroundf(fy);
            if (lx != -9999 && abs(x - lx) + abs(y - ly) > 1) stamp(r, lx, y, width, type, clear, wear); /* no diagonal gaps */
            stamp(r, x, y, width, type, clear, wear);
            lx = x;
            ly = y;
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
        gen_path(r, pts, 2, type, width, wobble, true, false, rng_next(&s));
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

EditResult gen_frame(Region *r, int x0, int y0, int x1, int y1, int type)
{
    order_rect(&x0, &y0, &x1, &y1);
    for (int x = x0; x <= x1; x++) {
        if (region_in_bounds(x, y0)) edit_put(r, x, y0, type);
        if (region_in_bounds(x, y1)) edit_put(r, x, y1, type);
    }
    for (int y = y0; y <= y1; y++) {
        if (region_in_bounds(x0, y)) edit_put(r, x0, y, type);
        if (region_in_bounds(x1, y)) edit_put(r, x1, y, type);
    }
    return EDIT_OK;
}

EditResult gen_frame_region(Region *r, int x, int y, int type, bool outer)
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
            if (!region_in_bounds(nx, ny) || in[ny][nx]) continue;
            if (r->base[ny][nx] != b || r->cover[ny][nx] != c || r->feature[ny][nx] != f) continue;
            in[ny][nx] = true;
            st[top][0] = (int16_t)nx; st[top][1] = (int16_t)ny; top++;
        }
    }
    static bool edge[REGION_H][REGION_W];
    memset(edge, 0, sizeof edge);
    for (int yy = 0; yy < REGION_H; yy++)
        for (int xx = 0; xx < REGION_W; xx++) {
            if (!in[yy][xx]) continue;
            for (int i = 0; i < 4; i++) {
                int nx = xx + D[i][0], ny = yy + D[i][1];
                bool out = !region_in_bounds(nx, ny) || !in[ny][nx];
                if (!out) continue;
                if (outer) { if (region_in_bounds(nx, ny)) edge[ny][nx] = true; }
                else edge[yy][xx] = true;
            }
        }
    for (int yy = 0; yy < REGION_H; yy++)
        for (int xx = 0; xx < REGION_W; xx++)
            if (edge[yy][xx]) edit_put(r, xx, yy, type);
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

static const char *FURN_NAMES[FURN_COUNT] = { "none", "house", "tavern", "library", "smithy", "storage",
                                              "barracks", "throne", "kitchen", "shrine", "auto" };
FurnishPreset gen_furnish_parse(const char *s)
{
    for (int i = 0; i < FURN_COUNT; i++)
        if (strcmp(s, FURN_NAMES[i]) == 0) return (FurnishPreset)i;
    return (FurnishPreset)-1;
}
const char *gen_furnish_name(FurnishPreset p) { return p >= 0 && p < FURN_COUNT ? FURN_NAMES[p] : "?"; }

static bool is_wallish(int f)
{
    return f == TER_WALL || f == TER_WOODWALL || f == TER_WALLBRK || f == TER_WOODBRK || f == TER_WINDOW ||
           f == TER_WOODWIN || f == TER_CLIFF || f == TER_CAVEWALL || f == TER_FENCE;
}

static bool is_pathlike(const Region *r, int x, int y)
{
    int c = r->cover[y][x];
    return c == TER_COBBLE || c == TER_GRAVEL || c == TER_TILEFLR || r->feature[y][x] == TER_BRIDGE ||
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

static void choose_door(const Region *r, int x0, int y0, int x1, int y1, DoorSide side, uint32_t *s, int *dx, int *dy)
{
    float best = -1e9f;
    *dx = -1;
    *dy = -1;
    struct { DoorSide sd; int nx, ny; } sides[4] = { { DOOR_N, 0, -1 }, { DOOR_S, 0, 1 }, { DOOR_W, -1, 0 }, { DOOR_E, 1, 0 } };
    for (int k = 0; k < 4; k++) {
        if (side != DOOR_AUTO && side != sides[k].sd) continue;
        int nx = sides[k].nx, ny = sides[k].ny;
        if (ny) {
            int y = ny < 0 ? y0 : y1;
            for (int x = x0 + 1; x < x1; x++) {
                float sc = door_score(r, x, y, nx, ny, x0, y0, x1, y1) + frand(s) * 0.5f;
                if (sc > best) { best = sc; *dx = x; *dy = y; }
            }
        } else {
            int x = nx < 0 ? x0 : x1;
            for (int y = y0 + 1; y < y1; y++) {
                float sc = door_score(r, x, y, nx, ny, x0, y0, x1, y1) + frand(s) * 0.5f;
                if (sc > best) { best = sc; *dx = x; *dy = y; }
            }
        }
    }
}

static int window_for(int wall) { return wall == TER_WOODWALL ? TER_WOODWIN : TER_WINDOW; }

static void add_windows(Region *r, int x0, int y0, int x1, int y1, int wall, int n, int doorx, int doory, uint32_t *s)
{
    for (int tries = 0; n > 0 && tries < 200; tries++) {
        int side = irand(s, 0, 3), x, y;
        if (side < 2) { x = irand(s, x0 + 1, x1 - 1); y = side ? y1 : y0; }
        else { y = irand(s, y0 + 1, y1 - 1); x = side == 2 ? x0 : x1; }
        if (abs(x - doorx) + abs(y - doory) <= 1 || r->feature[y][x] != wall) continue;
        bool near = false; /* no two windows adjacent */
        for (int k = -1; k <= 1; k += 2)
            near |= (region_in_bounds(x + k, y) && r->feature[y][x + k] == window_for(wall)) ||
                    (region_in_bounds(x, y + k) && r->feature[y + k][x] == window_for(wall));
        if (near) continue;
        r->feature[y][x] = TERRAIN_NONE;
        edit_put(r, x, y, window_for(wall));
        n--;
    }
}

static void clear_rect(Region *r, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            r->feature[y][x] = TERRAIN_NONE;
            int e;
            while ((e = region_entity_at(r, x, y)) >= 0) edit_remove_entity_at(r, x, y);
        }
}

EditResult gen_building(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, DoorSide door, bool locked,
                        int windows, FurnishPreset furnish, uint32_t seed, int *door_x, int *door_y)
{
    order_rect(&x0, &y0, &x1, &y1);
    if (x1 - x0 < 2 || y1 - y0 < 2) return EDIT_ERR_BAD_ARG;
    uint32_t s = seed_init(seed);
    int dx = -1, dy = -1;
    clear_rect(r, x0, y0, x1, y1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (region_in_bounds(x, y) && floor >= 0) edit_put(r, x, y, floor);
    gen_frame(r, x0, y0, x1, y1, wall);
    if (door != DOOR_NONE) choose_door(r, x0, y0, x1, y1, door, &s, &dx, &dy); /* scores the outside + inside */
    if (dx >= 0) {
        r->feature[dy][dx] = TERRAIN_NONE;
        edit_put(r, dx, dy, locked ? TER_DOORLOCK : TER_DOOR);
    }
    add_windows(r, x0, y0, x1, y1, wall, windows, dx, dy, &s);
    if (furnish != FURN_NONE) gen_furnish(r, x0 + 1, y0 + 1, x1 - 1, y1 - 1, furnish, rng_next(&s));
    if (door_x) *door_x = dx;
    if (door_y) *door_y = dy;
    return EDIT_OK;
}

/* ---- floorplan (binary space partition) --------------------------------- */
typedef struct { int x0, y0, x1, y1; } Rect;
typedef struct { bool vertical; int pos, a, b; } Split; /* wall line at pos, spanning a..b */

static void bsp(Rect rc, int min_room, uint32_t *s, Rect *rooms, int *nr, Split *splits, int *ns, int depth)
{
    int w = rc.x1 - rc.x0, h = rc.y1 - rc.y0; /* wall-to-wall distances */
    bool can_v = w >= 2 * min_room + 2, can_h = h >= 2 * min_room + 2;
    if ((!can_v && !can_h) || *nr >= 30 || (depth > 1 && frand(s) < 0.12f)) {
        rooms[(*nr)++] = rc;
        return;
    }
    bool vertical = can_v && (!can_h || w > h || (w == h && frand(s) < 0.5f));
    if (vertical) {
        int p = irand(s, rc.x0 + min_room + 1, rc.x1 - min_room - 1);
        splits[(*ns)++] = (Split){ true, p, rc.y0, rc.y1 };
        bsp((Rect){ rc.x0, rc.y0, p, rc.y1 }, min_room, s, rooms, nr, splits, ns, depth + 1);
        bsp((Rect){ p, rc.y0, rc.x1, rc.y1 }, min_room, s, rooms, nr, splits, ns, depth + 1);
    } else {
        int p = irand(s, rc.y0 + min_room + 1, rc.y1 - min_room - 1);
        splits[(*ns)++] = (Split){ false, p, rc.x0, rc.x1 };
        bsp((Rect){ rc.x0, rc.y0, rc.x1, p }, min_room, s, rooms, nr, splits, ns, depth + 1);
        bsp((Rect){ rc.x0, p, rc.x1, rc.y1 }, min_room, s, rooms, nr, splits, ns, depth + 1);
    }
}

int gen_floorplan(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, int min_room, DoorSide door,
                  FurnishPreset furnish, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    if (min_room < 2) min_room = 2;
    if (x1 - x0 < 4 || y1 - y0 < 4) return 0;
    uint32_t s = seed_init(seed);
    int odx = -1, ody = -1;
    clear_rect(r, x0, y0, x1, y1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (region_in_bounds(x, y) && floor >= 0) edit_put(r, x, y, floor);
    gen_frame(r, x0, y0, x1, y1, wall);
    static Rect rooms[32];
    static Split splits[32];
    int nr = 0, ns = 0;
    bsp((Rect){ x0, y0, x1, y1 }, min_room, &s, rooms, &nr, splits, &ns, 0);
    for (int i = 0; i < ns; i++) { /* draw all partition walls first */
        Split sp = splits[i];
        for (int k = sp.a; k <= sp.b; k++) {
            int x = sp.vertical ? sp.pos : k, y = sp.vertical ? k : sp.pos;
            if (region_in_bounds(x, y)) edit_put(r, x, y, wall);
        }
    }
    for (int i = 0; i < ns; i++) { /* then one door per split where both sides are open floor */
        Split sp = splits[i];
        int cand[64], nc = 0;
        for (int k = sp.a + 1; k < sp.b && nc < 64; k++) {
            int x = sp.vertical ? sp.pos : k, y = sp.vertical ? k : sp.pos;
            int ax = sp.vertical ? x - 1 : x, ay = sp.vertical ? y : y - 1;
            int bx = sp.vertical ? x + 1 : x, by = sp.vertical ? y : y + 1;
            if (!region_in_bounds(ax, ay) || !region_in_bounds(bx, by)) continue;
            if (is_wallish(r->feature[ay][ax]) || is_wallish(r->feature[by][bx])) continue;
            cand[nc++] = k;
        }
        if (!nc) continue;
        int k = cand[irand(&s, 0, nc - 1)];
        int x = sp.vertical ? sp.pos : k, y = sp.vertical ? k : sp.pos;
        r->feature[y][x] = TERRAIN_NONE;
        edit_put(r, x, y, frand(&s) < 0.5f ? TER_DOOROPEN : TER_DOOR);
    }
    if (door != DOOR_NONE) choose_door(r, x0, y0, x1, y1, door, &s, &odx, &ody); /* after inner walls exist */
    if (odx >= 0) {
        r->feature[ody][odx] = TERRAIN_NONE;
        edit_put(r, odx, ody, TER_DOOR);
    }
    add_windows(r, x0, y0, x1, y1, wall, (x1 - x0 + y1 - y0) / 6, odx, ody, &s);
    if (furnish != FURN_NONE) {
        int big = 0; /* the largest room gets the "main" preset */
        for (int i = 1; i < nr; i++)
            if ((rooms[i].x1 - rooms[i].x0) * (rooms[i].y1 - rooms[i].y0) >
                (rooms[big].x1 - rooms[big].x0) * (rooms[big].y1 - rooms[big].y0)) big = i;
        static const FurnishPreset small_rooms[] = { FURN_HOUSE, FURN_STORAGE, FURN_LIBRARY, FURN_KITCHEN, FURN_BARRACKS };
        for (int i = 0; i < nr; i++) {
            FurnishPreset p = furnish;
            if (furnish == FURN_AUTO) p = i == big ? FURN_TAVERN : small_rooms[irand(&s, 0, 4)];
            gen_furnish(r, rooms[i].x0 + 1, rooms[i].y0 + 1, rooms[i].x1 - 1, rooms[i].y1 - 1, p, rng_next(&s));
        }
    }
    return nr;
}

/* ---- furnishing --------------------------------------------------------- */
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

static bool against_wall(const Region *r, int x, int y)
{
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int i = 0; i < 4; i++) {
        int nx = x + D[i][0], ny = y + D[i][1];
        if (region_in_bounds(nx, ny) && is_wallish(r->feature[ny][nx])) return true;
    }
    return false;
}

static bool free_tile(const Region *r, int x, int y)
{
    return region_in_bounds(x, y) && region_walkable(r, x, y) && region_entity_at(r, x, y) < 0 && !near_door(r, x, y) &&
           !(x == r->spawn_x && y == r->spawn_y);
}

/* Is the free floor inside the rectangle still one connected area? (Doors
 * sit on the walls around it and their neighbours are kept free, so this
 * keeps every door reachable from every other.) */
static bool room_connected(const Region *r, int x0, int y0, int x1, int y1)
{
    static bool seen[REGION_H][REGION_W];
    static int16_t q[REGION_W * REGION_H][2];
    int total = 0, qh = 0, qt = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            seen[y][x] = false;
            if (region_in_bounds(x, y) && region_passable(r, x, y)) {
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
            if (nx < x0 || ny < y0 || nx > x1 || ny > y1 || seen[ny][nx] || !region_passable(r, nx, ny)) continue;
            seen[ny][nx] = true;
            q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
        }
    }
    return qt == total;
}

/* Place an entity unless doing so would cut the room in two. */
static bool place_keep_open(Region *r, int type, int x, int y, const char *props, int x0, int y0, int x1, int y1)
{
    if (edit_place_entity(r, type, x, y, props) != EDIT_OK) return false;
    if (!(ENTITY_DEFS[type].flags & E_BLOCKS) || room_connected(r, x0, y0, x1, y1)) return true;
    edit_remove_entity_at(r, x, y);
    return false;
}

/* Place `count` of entity type along walls (wall) or in the open middle. */
static int put_items(Region *r, int x0, int y0, int x1, int y1, int type, int count, bool wall, uint32_t *s)
{
    int placed = 0;
    for (int tries = 0; placed < count && tries < 120; tries++) {
        int x = irand(s, x0, x1), y = irand(s, y0, y1);
        if (!free_tile(r, x, y)) continue;
        if (wall != against_wall(r, x, y)) continue;
        if (!wall) { /* keep middles airy: nothing blocking right next to it */
            bool crowded = false;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int e = region_in_bounds(x + dx, y + dy) ? region_entity_at(r, x + dx, y + dy) : -1;
                    if ((dx || dy) && e >= 0 && (ENTITY_DEFS[r->entities[e].type].flags & E_BLOCKS)) crowded = true;
                }
            if (crowded && (ENTITY_DEFS[type].flags & E_BLOCKS)) continue;
        }
        if (place_keep_open(r, type, x, y, NULL, x0, y0, x1, y1)) placed++;
    }
    return placed;
}

/* Table with chairs on free sides. */
static void table_set(Region *r, int x0, int y0, int x1, int y1, uint32_t *s)
{
    for (int tries = 0; tries < 40; tries++) {
        int x = irand(s, x0 + 1, x1 - 1), y = irand(s, y0 + 1, y1 - 1);
        if (!free_tile(r, x, y) || against_wall(r, x, y)) continue;
        if (!place_keep_open(r, ENT_TABLE, x, y, NULL, x0, y0, x1, y1)) continue;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        int chairs = 0, start = irand(s, 0, 3);
        for (int k = 0; k < 4 && chairs < 2; k++) {
            int i = (start + k) % 4;
            if (free_tile(r, x + D[i][0], y + D[i][1]) && frand(s) < 0.75f) {
                edit_place_entity(r, ENT_CHAIR, x + D[i][0], y + D[i][1], NULL);
                chairs++;
            }
        }
        return;
    }
}

EditResult gen_furnish(Region *r, int x0, int y0, int x1, int y1, FurnishPreset p, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int area = (x1 - x0 + 1) * (y1 - y0 + 1);
    int k = area / 16 + 1; /* scale counts with room size */
    if (area < 9) { /* closets get one thing at most */
        static const int small[] = { ENT_CRATE, ENT_BARREL, ENT_CHEST, ENT_DRESSER };
        if (p != FURN_NONE) put_items(r, x0, y0, x1, y1, small[irand(&s, 0, 3)], 1, true, &s);
        return EDIT_OK;
    }
    switch (p) {
    case FURN_NONE: case FURN_AUTO: case FURN_COUNT: break;
    case FURN_HOUSE:
        put_items(r, x0, y0, x1, y1, ENT_BED, 1, true, &s);
        put_items(r, x0, y0, x1, y1, frand(&s) < 0.5f ? ENT_WARDROBE : ENT_DRESSER, 1, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_CHEST, 1, true, &s);
        if (area >= 12) table_set(r, x0, y0, x1, y1, &s);
        put_items(r, x0, y0, x1, y1, ENT_FIREPLACE, area > 30 ? 1 : 0, true, &s);
        break;
    case FURN_TAVERN:
        for (int i = 0; i < IMAX(1, IMIN(4, area / 24)); i++) table_set(r, x0, y0, x1, y1, &s);
        put_items(r, x0, y0, x1, y1, ENT_BARREL, IMIN(3, k), true, &s);
        put_items(r, x0, y0, x1, y1, ENT_FIREPLACE, area > 24 ? 1 : 0, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_BENCH, area > 24 ? 2 : 0, true, &s);
        break;
    case FURN_LIBRARY:
        put_items(r, x0, y0, x1, y1, ENT_BOOKSHELF, IMIN(8, area / 4), true, &s);
        table_set(r, x0, y0, x1, y1, &s);
        put_items(r, x0, y0, x1, y1, ENT_CANDELABRA, 1, false, &s);
        break;
    case FURN_SMITHY:
        put_items(r, x0, y0, x1, y1, ENT_ANVIL, 1, false, &s);
        put_items(r, x0, y0, x1, y1, ENT_FIREPLACE, 1, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_BARREL, 2, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_CRATE, 2, true, &s);
        break;
    case FURN_STORAGE:
        put_items(r, x0, y0, x1, y1, ENT_CRATE, IMIN(6, area / 4), true, &s);
        put_items(r, x0, y0, x1, y1, ENT_BARREL, IMIN(4, area / 6), true, &s);
        put_items(r, x0, y0, x1, y1, ENT_CHEST, 1, true, &s);
        break;
    case FURN_BARRACKS:
        put_items(r, x0, y0, x1, y1, ENT_BED, IMIN(6, area / 6), true, &s);
        put_items(r, x0, y0, x1, y1, ENT_CHEST, 2, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_TORCH, 1, true, &s);
        break;
    case FURN_THRONE: {
        int cx = (x0 + x1) / 2;
        for (int y = y0; y <= y1; y++)
            if (region_in_bounds(cx, y)) edit_put(r, cx, y, TER_CARPET);
        if (free_tile(r, cx, y0)) edit_place_entity(r, ENT_CHAIR, cx, y0, "name=\"Throne\"");
        for (int y = y0 + 1; y <= y1; y += 3) {
            if (free_tile(r, x0, y)) edit_place_entity(r, ENT_CANDELABRA, x0, y, NULL);
            if (free_tile(r, x1, y)) edit_place_entity(r, ENT_CANDELABRA, x1, y, NULL);
        }
        put_items(r, x0, y0, x1, y1, ENT_STATUE, 2, true, &s);
        break;
    }
    case FURN_KITCHEN:
        put_items(r, x0, y0, x1, y1, ENT_FIREPLACE, 1, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_BARREL, 2, true, &s);
        table_set(r, x0, y0, x1, y1, &s);
        put_items(r, x0, y0, x1, y1, ENT_CRATE, 1, true, &s);
        break;
    case FURN_SHRINE: {
        int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        if (free_tile(r, cx, cy)) edit_place_entity(r, ENT_ALTAR, cx, cy, NULL);
        put_items(r, x0, y0, x1, y1, ENT_CANDELABRA, 2, true, &s);
        put_items(r, x0, y0, x1, y1, ENT_STATUE, 2, true, &s);
        break;
    }
    }
    return EDIT_OK;
}

/* ---- ruins -------------------------------------------------------------- */
EditResult gen_ruin(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float decay, uint32_t seed)
{
    order_rect(&x0, &y0, &x1, &y1);
    uint32_t s = seed_init(seed);
    int broken = wall == TER_WOODWALL ? TER_WOODBRK : TER_WALLBRK;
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
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            bool solid = m[y][x] || lab[y][x] != best;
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
                if (!openable && !region_passable(r, nx, ny)) continue;
                reach[ny][nx] = true;
                q[qt][0] = (int16_t)nx; q[qt][1] = (int16_t)ny; qt++;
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
    snprintf(out, cap, "spawn %s; reachable %d/%d walkable tiles; %d unreachable entities%s%s",
             v.spawn_ok ? "ok" : "BLOCKED", v.reachable, v.walkable, v.unreachable_entities,
             v.unreachable_entities ? " (first: " : "", v.unreachable_entities ? v.first_unreachable : "");
    if (v.unreachable_entities) {
        size_t n = strlen(out);
        if (n + 2 < cap) strcat(out, ")");
    }
}
