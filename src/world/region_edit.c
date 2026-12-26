#include "region_edit.h"

#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../core/props.h"
#include "../core/util.h"
#include "registry.h"

const char *edit_result_str(EditResult r)
{
    switch (r) {
    case EDIT_OK: return "ok";
    case EDIT_ERR_BOUNDS: return "out of bounds";
    case EDIT_ERR_UNKNOWN_TYPE: return "unknown type";
    case EDIT_ERR_FULL: return "region entity limit reached";
    case EDIT_ERR_NOT_FOUND: return "no entity there";
    case EDIT_ERR_TOO_LONG: return "property too long";
    case EDIT_ERR_BAD_ARG: return "bad argument";
    case EDIT_ERR_CONSTRAINT: return "feature not allowed on that base terrain";
    }
    return "?";
}

static bool valid_paint(int t) { return terrain_is_base(t) || terrain_is_feature(t) || t == FEATURE_NONE; }
static bool valid_entity(int t)  { return t >= 0 && t < ENT_COUNT; }

/* Write one tile on the layer implied by the terrain type (no bounds check).
 * Enforces allowed_on: a feature is refused on a disallowed base (returns
 * false), and changing a base clears a feature that is no longer allowed. */
static bool put(Region *r, int x, int y, int t)
{
    if (terrain_is_base(t)) {
        r->base[y][x] = (uint8_t)t;
        if (!terrain_feature_allowed(r->feature[y][x], t)) r->feature[y][x] = FEATURE_NONE;
        return true;
    }
    if (!terrain_feature_allowed(t, r->base[y][x])) return false;
    r->feature[y][x] = (uint8_t)t; /* feature type or FEATURE_NONE */
    return true;
}

/* Result for an area operation: OK if anything was written, CONSTRAINT if
 * tiles were in bounds but all refused, BOUNDS if nothing was in bounds. */
static EditResult area_result(int placed, int refused)
{
    return placed ? EDIT_OK : refused ? EDIT_ERR_CONSTRAINT : EDIT_ERR_BOUNDS;
}

EditResult edit_set_terrain(Region *r, int x, int y, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    return put(r, x, y, terrain) ? EDIT_OK : EDIT_ERR_CONSTRAINT;
}

EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (radius < 0) radius = 0;
    int placed = 0, refused = 0;
    for (int y = cy - radius; y <= cy + radius; y++)
        for (int x = cx - radius; x <= cx + radius; x++)
            if (region_in_bounds(x, y)) { if (put(r, x, y, terrain)) placed++; else refused++; }
    return area_result(placed, refused);
}

/* Bresenham walk calling stamp() for each point. */
typedef EditResult (*StampFn)(Region *, int, int, int, int);

static EditResult walk_line(Region *r, int x0, int y0, int x1, int y1, int radius, int arg, StampFn stamp)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int placed = 0, refused = 0;
    for (;;) {
        EditResult res = stamp(r, x0, y0, radius, arg);
        if (res == EDIT_OK) placed++;
        else if (res == EDIT_ERR_CONSTRAINT) refused++;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    return area_result(placed, refused);
}

EditResult edit_brush_line(Region *r, int x0, int y0, int x1, int y1, int radius, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    return walk_line(r, x0, y0, x1, y1, radius, terrain, edit_brush);
}

EditResult edit_fill_rect(Region *r, int x0, int y0, int x1, int y1, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    int placed = 0, refused = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (region_in_bounds(x, y)) { if (put(r, x, y, terrain)) placed++; else refused++; }
    return area_result(placed, refused);
}

EditResult edit_flood_fill(Region *r, int x, int y, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    bool base_layer = terrain_is_base(terrain);
    int want_base = r->base[y][x], want_feat = r->feature[y][x];
    if (base_layer ? want_base == terrain : want_feat == terrain) return EDIT_OK;
    if (!base_layer && !terrain_feature_allowed(terrain, want_base)) return EDIT_ERR_CONSTRAINT;

    static bool seen[REGION_H][REGION_W];
    static int16_t stack[REGION_W * REGION_H][2];
    memset(seen, 0, sizeof seen);
    int top = 0;
    stack[top][0] = (int16_t)x; stack[top][1] = (int16_t)y; top++;
    seen[y][x] = true;
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    while (top > 0) {
        top--;
        int px = stack[top][0], py = stack[top][1];
        put(r, px, py, terrain);
        for (int i = 0; i < 4; i++) {
            int nx = px + D[i][0], ny = py + D[i][1];
            if (!region_in_bounds(nx, ny) || seen[ny][nx]) continue;
            bool match = base_layer ? r->base[ny][nx] == want_base
                                    : (r->feature[ny][nx] == want_feat && r->base[ny][nx] == want_base);
            if (!match) continue;
            seen[ny][nx] = true;
            stack[top][0] = (int16_t)nx; stack[top][1] = (int16_t)ny; top++;
        }
    }
    return EDIT_OK;
}

void noise_params_default(NoiseParams *np)
{
    memset(np, 0, sizeof *np);
    np->seed = 1;
    np->scale = 16.0f;
    np->octaves = 3;
    np->persistence = 0.5f;
    np->bands[np->n_bands++] = (NoiseBand){ TER_WATER, 2 };
    np->bands[np->n_bands++] = (NoiseBand){ TER_SAND, 1 };
    np->bands[np->n_bands++] = (NoiseBand){ TER_DIRT, 7 };
    np->bands[np->n_bands++] = (NoiseBand){ TER_STONE, 2 };
}

void feature_noise_params_default(NoiseParams *np)
{
    memset(np, 0, sizeof *np);
    np->seed = 2;
    np->scale = 8.0f;
    np->octaves = 3;
    np->persistence = 0.5f;
    static const NoiseBand def[] = {
        { FEATURE_NONE, 3 }, { TER_GRASS, 8 }, { TER_TALLGRASS, 3 }, { TER_FLOWERS, 1 }, { TER_BUSH, 1 },
        { TER_TREE, 4 },     { TER_PINE, 2 },  { TER_CACTUS, 1 },    { TER_PEBBLES, 1 }, { TER_BOULDER, 1 },
        { TER_MOSS, 3 },
    };
    for (size_t i = 0; i < sizeof def / sizeof def[0]; i++) np->bands[np->n_bands++] = def[i];
}

static int cmp_float(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

EditResult edit_noise_base(Region *r, const NoiseParams *np)
{
    float total = 0;
    for (int i = 0; i < np->n_bands; i++) {
        if (!terrain_is_base(np->bands[i].terrain)) return EDIT_ERR_UNKNOWN_TYPE;
        if (np->bands[i].weight > 0) total += np->bands[i].weight;
    }
    if (total <= 0 || np->n_bands < 1 || np->n_bands > NOISE_MAX_BANDS) return EDIT_ERR_BAD_ARG;

    Perlin pn;
    perlin_init(&pn, np->seed);
    float scale = np->scale < 1.0f ? 1.0f : np->scale;
    int oct = np->octaves < 1 ? 1 : np->octaves > 8 ? 8 : np->octaves;
    float pers = np->persistence <= 0 ? 0.5f : np->persistence;

    static float val[REGION_H][REGION_W];
    static float sorted[REGION_H * REGION_W];
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            val[y][x] = perlin_fbm(&pn, (float)x / scale, (float)y / scale, oct, pers);
            sorted[y * REGION_W + x] = val[y][x];
        }
    qsort(sorted, REGION_H * REGION_W, sizeof(float), cmp_float);

    /* quantile thresholds: band i covers values up to thresh[i] */
    const int N = REGION_H * REGION_W;
    float thresh[NOISE_MAX_BANDS];
    int band_terrain[NOISE_MAX_BANDS], nb = 0;
    float cum = 0;
    for (int i = 0; i < np->n_bands; i++) {
        if (np->bands[i].weight <= 0) continue;
        cum += np->bands[i].weight;
        int idx = (int)((cum / total) * (float)N) - 1;
        idx = idx < 0 ? 0 : idx >= N ? N - 1 : idx;
        thresh[nb] = sorted[idx];
        band_terrain[nb] = np->bands[i].terrain;
        nb++;
    }
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            int b = 0;
            while (b < nb - 1 && val[y][x] > thresh[b]) b++;
            r->base[y][x] = (uint8_t)band_terrain[b];
        }
    region_enforce_constraints(r); /* features that no longer fit their new base go away */
    return EDIT_OK;
}

EditResult edit_noise_features(Region *r, const NoiseParams *np)
{
    if (np->n_bands < 1 || np->n_bands > NOISE_MAX_BANDS) return EDIT_ERR_BAD_ARG;
    bool any_weight = false;
    for (int i = 0; i < np->n_bands; i++) {
        int t = np->bands[i].terrain;
        if (!terrain_is_feature(t) && t != FEATURE_NONE) return EDIT_ERR_UNKNOWN_TYPE;
        if (np->bands[i].weight > 0) any_weight = true;
    }
    if (!any_weight) return EDIT_ERR_BAD_ARG;

    Perlin pn;
    perlin_init(&pn, np->seed ^ 0x5F3759DFu); /* decorrelate from base noise with the same seed */
    float scale = np->scale < 1.0f ? 1.0f : np->scale;
    int oct = np->octaves < 1 ? 1 : np->octaves > 8 ? 8 : np->octaves;
    float pers = np->persistence <= 0 ? 0.5f : np->persistence;

    /* A tile is "managed" (regenerated) if it is empty or holds one of the
     * listed features; walls, doors, bridges etc. that are not listed stay. */
    static float val[REGION_H][REGION_W];
    static bool managed[REGION_H][REGION_W];
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            val[y][x] = perlin_fbm(&pn, (float)x / scale, (float)y / scale, oct, pers);
            int f = r->feature[y][x];
            bool m = f == FEATURE_NONE;
            for (int i = 0; i < np->n_bands && !m; i++) m = np->bands[i].terrain == f;
            managed[y][x] = m;
        }

    /* Each base terrain is handled separately: only the bands allowed on that
     * base compete, with weights renormalised among them, and quantiles are
     * taken over that base's tiles. So "cactus:1 none:3" means a quarter of
     * the SAND is cactus, wherever the sand is. */
    static float sorted[REGION_H * REGION_W];
    for (int b = 0; b < TER_BASE_COUNT; b++) {
        int band_t[NOISE_MAX_BANDS], nb = 0;
        float band_w[NOISE_MAX_BANDS], total = 0;
        for (int i = 0; i < np->n_bands; i++) {
            int t = np->bands[i].terrain;
            if (np->bands[i].weight <= 0 || !terrain_feature_allowed(t, b)) continue;
            band_t[nb] = t;
            band_w[nb] = np->bands[i].weight;
            total += band_w[nb];
            nb++;
        }
        if (nb == 0) continue;

        int n = 0;
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++)
                if (managed[y][x] && r->base[y][x] == b) sorted[n++] = val[y][x];
        if (n == 0) continue;
        qsort(sorted, (size_t)n, sizeof(float), cmp_float);

        float thresh[NOISE_MAX_BANDS], cum = 0;
        for (int i = 0; i < nb; i++) {
            cum += band_w[i];
            int idx = (int)((cum / total) * (float)n) - 1;
            thresh[i] = sorted[idx < 0 ? 0 : idx >= n ? n - 1 : idx];
        }
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++) {
                if (!managed[y][x] || r->base[y][x] != b) continue;
                int i = 0;
                while (i < nb - 1 && val[y][x] > thresh[i]) i++;
                r->feature[y][x] = (uint8_t)band_t[i];
            }
    }
    return EDIT_OK;
}

static void remove_index(Region *r, int i)
{
    memmove(&r->entities[i], &r->entities[i + 1], (size_t)(r->n_entities - i - 1) * sizeof(Entity));
    r->n_entities--;
}

EditResult edit_place_entity(Region *r, int type, int x, int y, const char *props)
{
    if (!valid_entity(type)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    if (type == ENT_PLAYER) return edit_set_spawn(r, x, y);
    if (props && strlen(props) >= ENTITY_PROPS_CAP) return EDIT_ERR_TOO_LONG;

    int existing = region_entity_at(r, x, y);
    if (existing >= 0) remove_index(r, existing);
    if (r->n_entities >= REGION_MAX_ENTITIES) return EDIT_ERR_FULL;

    Entity *e = &r->entities[r->n_entities++];
    memset(e, 0, sizeof *e);
    e->type = (uint16_t)type;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    str_copy(e->props, sizeof e->props, props ? props : "");
    return EDIT_OK;
}

EditResult edit_remove_entity_at(Region *r, int x, int y)
{
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    int i = region_entity_at(r, x, y);
    if (i < 0) return EDIT_ERR_NOT_FOUND;
    remove_index(r, i);
    return EDIT_OK;
}

EditResult edit_erase_entities(Region *r, int cx, int cy, int radius)
{
    if (radius < 0) radius = 0;
    bool any = false;
    for (int i = r->n_entities - 1; i >= 0; i--) {
        const Entity *e = &r->entities[i];
        if (abs(e->x - cx) <= radius && abs(e->y - cy) <= radius) { remove_index(r, i); any = true; }
    }
    return any ? EDIT_OK : EDIT_ERR_NOT_FOUND;
}

EditResult edit_move_entity(Region *r, int fx, int fy, int tx, int ty)
{
    if (!region_in_bounds(fx, fy) || !region_in_bounds(tx, ty)) return EDIT_ERR_BOUNDS;
    int i = region_entity_at(r, fx, fy);
    if (i < 0) return EDIT_ERR_NOT_FOUND;
    if (fx == tx && fy == ty) return EDIT_OK;
    int other = region_entity_at(r, tx, ty);
    if (other >= 0) {
        remove_index(r, other);
        if (other < i) i--;
    }
    r->entities[i].x = (int16_t)tx;
    r->entities[i].y = (int16_t)ty;
    return EDIT_OK;
}

EditResult edit_set_entity_prop(Region *r, int x, int y, const char *key, const char *value)
{
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    if (!key || !*key || strchr(key, '=') || strchr(key, ' ') || strchr(key, '"')) return EDIT_ERR_BAD_ARG;
    int i = region_entity_at(r, x, y);
    if (i < 0) return EDIT_ERR_NOT_FOUND;
    if (!prop_set(r->entities[i].props, sizeof r->entities[i].props, key, value)) return EDIT_ERR_TOO_LONG;
    return EDIT_OK;
}

EditResult edit_set_spawn(Region *r, int x, int y)
{
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    r->spawn_x = x;
    r->spawn_y = y;
    return EDIT_OK;
}

EditResult edit_set_meta(Region *r, const char *key, const char *value)
{
    if (!value) value = "";
    if (strchr(value, '\n')) return EDIT_ERR_BAD_ARG;
    if (strcmp(key, "name") == 0) return str_copy(r->name, sizeof r->name, value) ? EDIT_OK : EDIT_ERR_TOO_LONG;
    if (strcmp(key, "biome") == 0) return str_copy(r->biome, sizeof r->biome, value) ? EDIT_OK : EDIT_ERR_TOO_LONG;
    if (strcmp(key, "description") == 0)
        return str_copy(r->description, sizeof r->description, value) ? EDIT_OK : EDIT_ERR_TOO_LONG;
    return EDIT_ERR_BAD_ARG;
}
