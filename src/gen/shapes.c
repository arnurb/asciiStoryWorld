/* shapes.c — Simple shapes: blobs, rings, rectangle and area outlines. */
#include "gen_internal.h"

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
