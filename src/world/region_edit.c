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

static bool valid_paint(int t) { return terrain_is_base(t) || terrain_is_cover(t) || terrain_is_feature(t); }
static bool valid_entity(int t)  { return t >= 0 && t < ENT_COUNT; }

/* Write one tile on the layer implied by the type (no bounds check), with
 * constraint checks and the cascade. Returns false if refused. */
bool edit_put(Region *r, int x, int y, int t)
{
    if (terrain_is_base(t)) {
        r->base[y][x] = (uint8_t)t;
    } else if (terrain_is_cover(t)) {
        if (!terrain_cover_allowed(t, r->base[y][x])) return false;
        r->cover[y][x] = (uint8_t)t;
    } else {
        if (!terrain_feature_allowed(t, r->base[y][x], r->cover[y][x])) return false;
        r->feature[y][x] = (uint8_t)t;
        return true;
    }
    region_fix_tile(r, x, y); /* drop upper layers that no longer fit */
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
    return edit_put(r, x, y, terrain) ? EDIT_OK : EDIT_ERR_CONSTRAINT;
}

EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (radius < 0) radius = 0;
    int placed = 0, refused = 0;
    for (int y = cy - radius; y <= cy + radius; y++)
        for (int x = cx - radius; x <= cx + radius; x++)
            if (region_in_bounds(x, y)) { if (edit_put(r, x, y, terrain)) placed++; else refused++; }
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
            if (region_in_bounds(x, y)) { if (edit_put(r, x, y, terrain)) placed++; else refused++; }
    return area_result(placed, refused);
}

EditResult edit_replace_rect(Region *r, int x0, int y0, int x1, int y1, int from, int to)
{
    int layer = to != TERRAIN_NONE ? terrain_layer(to) : terrain_layer(from);
    if (to != TERRAIN_NONE && !valid_paint(to)) return EDIT_ERR_UNKNOWN_TYPE;
    if (from != TERRAIN_ANY && from != TERRAIN_NONE && !valid_paint(from)) return EDIT_ERR_UNKNOWN_TYPE;
    if (layer < 0) return EDIT_ERR_BAD_ARG;                       /* e.g. any -> none: use clear */
    if (from >= 0 && from != TERRAIN_NONE && terrain_layer(from) != layer) return EDIT_ERR_BAD_ARG;
    if (to == TERRAIN_NONE && layer == LAYER_BASE) return EDIT_ERR_BAD_ARG; /* base can't be empty */
    if (from == TERRAIN_NONE && layer == LAYER_BASE) return EDIT_ERR_BAD_ARG;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    int placed = 0, refused = 0, in = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            in++;
            int cur = layer == LAYER_BASE ? r->base[y][x] : layer == LAYER_COVER ? r->cover[y][x] : r->feature[y][x];
            if (from != TERRAIN_ANY && cur != from) continue;
            if (to == TERRAIN_NONE) {
                if (layer == LAYER_COVER) r->cover[y][x] = TERRAIN_NONE; else r->feature[y][x] = TERRAIN_NONE;
                region_fix_tile(r, x, y);
                placed++;
            } else if (edit_put(r, x, y, to)) placed++;
            else refused++;
        }
    if (!in) return EDIT_ERR_BOUNDS;
    return refused && !placed ? EDIT_ERR_CONSTRAINT : EDIT_OK; /* nothing matching is not an error */
}

/* Does (x,y) match the start tile on `layer` and every layer below it? */
static bool same_stack(const Region *r, int layer, int x, int y, int b, int c, int f)
{
    if (r->base[y][x] != b) return false;
    if (layer >= LAYER_COVER && r->cover[y][x] != c) return false;
    if (layer >= LAYER_FEATURE && r->feature[y][x] != f) return false;
    return true;
}

EditResult edit_flood_fill(Region *r, int x, int y, int terrain)
{
    if (!valid_paint(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    int layer = terrain_layer(terrain);
    int b = r->base[y][x], c = r->cover[y][x], f = r->feature[y][x];
    int current = layer == LAYER_BASE ? b : layer == LAYER_COVER ? c : f;
    if (current == terrain) return EDIT_OK;
    if (layer == LAYER_COVER && !terrain_cover_allowed(terrain, b)) return EDIT_ERR_CONSTRAINT;
    if (layer == LAYER_FEATURE && !terrain_feature_allowed(terrain, b, c)) return EDIT_ERR_CONSTRAINT;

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
        for (int i = 0; i < 4; i++) { /* expand before writing: matching uses the old stack */
            int nx = px + D[i][0], ny = py + D[i][1];
            if (!region_in_bounds(nx, ny) || seen[ny][nx] || !same_stack(r, layer, nx, ny, b, c, f)) continue;
            seen[ny][nx] = true;
            stack[top][0] = (int16_t)nx; stack[top][1] = (int16_t)ny; top++;
        }
        edit_put(r, px, py, terrain);
    }
    return EDIT_OK;
}

void noise_params_default(NoiseParams *np, TerrainLayer layer)
{
    memset(np, 0, sizeof *np);
    np->seed = 1 + (uint32_t)layer;
    np->octaves = 3;
    np->persistence = 0.5f;
    static const NoiseBand base_def[] = { { TER_WATER, 2 }, { TER_SAND, 1 }, { TER_DIRT, 7 }, { TER_STONE, 2 } };
    static const NoiseBand cover_def[] = { { TERRAIN_NONE, 2 }, { TER_GRASS, 8 }, { TER_GRAVEL, 1 }, { TER_MOSS, 2 } };
    static const NoiseBand feat_def[] = {
        { TERRAIN_NONE, 6 }, { TER_TALL_GRASS, 2 }, { TER_FLOWERS, 1 }, { TER_BUSH, 1 }, { TER_TREE, 3 },
        { TER_PINE, 1 },     { TER_CACTUS, 1 },    { TER_STONES, 1 },  { TER_BOULDER, 1 },
    };
    const NoiseBand *def = layer == LAYER_BASE ? base_def : layer == LAYER_COVER ? cover_def : feat_def;
    size_t n = layer == LAYER_BASE ? sizeof base_def / sizeof *base_def
             : layer == LAYER_COVER ? sizeof cover_def / sizeof *cover_def : sizeof feat_def / sizeof *feat_def;
    np->scale = layer == LAYER_BASE ? 16.0f : layer == LAYER_COVER ? 12.0f : 8.0f;
    for (size_t i = 0; i < n; i++) np->bands[np->n_bands++] = def[i];
}

/* Feature noise fills each (base, cover) combination separately. */
#define N_COVER_SLOTS (TER_COVER_END - TER_BASE_END + 1) /* every cover + "no cover" */
#define N_STACK_GROUPS (TER_BASE_END * N_COVER_SLOTS)
static int stack_group(int base, int cover)
{
    int slot = terrain_is_cover(cover) ? cover - TER_BASE_END : N_COVER_SLOTS - 1;
    return base * N_COVER_SLOTS + slot;
}
static int group_cover(int g)
{
    int slot = g % N_COVER_SLOTS;
    return slot == N_COVER_SLOTS - 1 ? TERRAIN_NONE : TER_BASE_END + slot;
}

static int cmp_float(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

EditResult edit_noise(Region *r, TerrainLayer layer, const NoiseParams *np)
{
    if (np->n_bands < 1 || np->n_bands > NOISE_MAX_BANDS) return EDIT_ERR_BAD_ARG;
    bool any_weight = false;
    for (int i = 0; i < np->n_bands; i++) {
        int t = np->bands[i].terrain;
        bool ok = terrain_layer(t) == (int)layer || (t == TERRAIN_NONE && layer != LAYER_BASE);
        if (!ok) return EDIT_ERR_UNKNOWN_TYPE;
        if (np->bands[i].weight > 0) any_weight = true;
    }
    if (!any_weight) return EDIT_ERR_BAD_ARG;

    static const uint32_t SALT[3] = { 0u, 0x9E3779B9u, 0x5F3759DFu }; /* decorrelate layers sharing a seed */
    Perlin pn;
    perlin_init(&pn, np->seed ^ SALT[layer]);
    float scale = np->scale < 1.0f ? 1.0f : np->scale;
    int oct = np->octaves < 1 ? 1 : np->octaves > 8 ? 8 : np->octaves;
    float pers = np->persistence <= 0 ? 0.5f : np->persistence;

    /* group[y][x]: which kind of ground below the tile (-1 = not managed) */
    static float val[REGION_H][REGION_W];
    static int group[REGION_H][REGION_W];
    _Static_assert(N_STACK_GROUPS < 4096, "group ids");
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            val[y][x] = perlin_fbm(&pn, (float)x / scale, (float)y / scale, oct, pers);
            if (layer == LAYER_BASE) { group[y][x] = 0; continue; }
            int cur = layer == LAYER_COVER ? r->cover[y][x] : r->feature[y][x];
            /* The noise tool owns empty tiles, every natural (T_SCATTER) type of
             * this layer — listed or not, so a band removed from the list
             * disappears on re-roll — and any explicitly listed type. Built
             * things (floors, walls, doors, bridges, tilled soil) are kept. */
            bool managed = cur == TERRAIN_NONE || (TERRAIN_DEFS[cur].flags & T_SCATTER);
            for (int i = 0; i < np->n_bands && !managed; i++) managed = np->bands[i].terrain == cur;
            /* group = the ground below: base for cover; (base, cover) pair for features */
            group[y][x] = !managed ? -1 : layer == LAYER_COVER ? r->base[y][x] : stack_group(r->base[y][x], r->cover[y][x]);
        }

    static float sorted[REGION_H * REGION_W];
    int n_groups = layer == LAYER_BASE ? 1 : layer == LAYER_COVER ? TER_BASE_END : N_STACK_GROUPS;
    for (int g = 0; g < n_groups; g++) {
        int band_t[NOISE_MAX_BANDS], nb = 0;
        float band_w[NOISE_MAX_BANDS], total = 0;
        for (int i = 0; i < np->n_bands; i++) {
            int t = np->bands[i].terrain;
            if (np->bands[i].weight <= 0) continue;
            if (layer == LAYER_COVER && !terrain_cover_allowed(t, g)) continue;
            if (layer == LAYER_FEATURE && !terrain_feature_allowed(t, g / N_COVER_SLOTS, group_cover(g))) continue;
            band_t[nb] = t;
            band_w[nb] = np->bands[i].weight;
            total += band_w[nb];
            nb++;
        }
        if (nb == 0) continue;

        int n = 0;
        for (int y = 0; y < REGION_H; y++)
            for (int x = 0; x < REGION_W; x++)
                if (group[y][x] == g) sorted[n++] = val[y][x];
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
                if (group[y][x] != g) continue;
                int i = 0;
                while (i < nb - 1 && val[y][x] > thresh[i]) i++;
                uint8_t v = (uint8_t)band_t[i];
                if (layer == LAYER_BASE) r->base[y][x] = v;
                else if (layer == LAYER_COVER) r->cover[y][x] = v;
                else r->feature[y][x] = v;
            }
    }
    region_enforce_constraints(r); /* cascade: upper layers that no longer fit go away */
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

EditResult edit_erase_rect(Region *r, int x0, int y0, int x1, int y1, unsigned layers)
{
    if (!(layers & ERASE_ALL)) return EDIT_ERR_BAD_ARG;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    bool any_in = false;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (!region_in_bounds(x, y)) continue;
            any_in = true;
            if (layers & ERASE_FEATURE) r->feature[y][x] = TERRAIN_NONE;
            if (layers & ERASE_COVER) { r->cover[y][x] = TERRAIN_NONE; region_fix_tile(r, x, y); }
        }
    if (layers & ERASE_ENTITY)
        for (int i = r->n_entities - 1; i >= 0; i--) {
            const Entity *e = &r->entities[i];
            if (e->x >= x0 && e->x <= x1 && e->y >= y0 && e->y <= y1) remove_index(r, i);
        }
    return any_in ? EDIT_OK : EDIT_ERR_BOUNDS;
}

EditResult edit_erase(Region *r, int cx, int cy, int radius, unsigned layers)
{
    if (radius < 0) radius = 0;
    return edit_erase_rect(r, cx - radius, cy - radius, cx + radius, cy + radius, layers);
}

unsigned edit_erase_parse(const char *s)
{
    unsigned m = 0;
    char buf[128];
    snprintf(buf, sizeof buf, "%s", s);
    for (char *tok = strtok(buf, ",+ "); tok; tok = strtok(NULL, ",+ ")) {
        if (strcmp(tok, "all") == 0) m |= ERASE_ALL;
        else if (strcmp(tok, "cover") == 0) m |= ERASE_COVER;
        else if (strcmp(tok, "feature") == 0 || strcmp(tok, "features") == 0) m |= ERASE_FEATURE;
        else if (strcmp(tok, "entity") == 0 || strcmp(tok, "entities") == 0) m |= ERASE_ENTITY;
        else return 0;
    }
    return m;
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
