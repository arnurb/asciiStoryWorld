#include "region_edit.h"

#include <stdlib.h>
#include <string.h>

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
    }
    return "?";
}

static bool valid_terrain(int t) { return t >= 0 && t < TER_COUNT; }
static bool valid_entity(int t)  { return t >= 0 && t < ENT_COUNT; }

EditResult edit_set_terrain(Region *r, int x, int y, int terrain)
{
    if (!valid_terrain(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    r->terrain[y][x] = (uint8_t)terrain;
    return EDIT_OK;
}

EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain)
{
    if (!valid_terrain(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (radius < 0) radius = 0;
    bool any = false;
    for (int y = cy - radius; y <= cy + radius; y++)
        for (int x = cx - radius; x <= cx + radius; x++)
            if (region_in_bounds(x, y)) { r->terrain[y][x] = (uint8_t)terrain; any = true; }
    return any ? EDIT_OK : EDIT_ERR_BOUNDS;
}

/* Bresenham walk calling stamp() for each point. */
typedef EditResult (*StampFn)(Region *, int, int, int, int);

static EditResult walk_line(Region *r, int x0, int y0, int x1, int y1, int radius, int arg, StampFn stamp)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    bool any = false;
    for (;;) {
        if (stamp(r, x0, y0, radius, arg) == EDIT_OK) any = true;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    return any ? EDIT_OK : EDIT_ERR_BOUNDS;
}

EditResult edit_brush_line(Region *r, int x0, int y0, int x1, int y1, int radius, int terrain)
{
    if (!valid_terrain(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    return walk_line(r, x0, y0, x1, y1, radius, terrain, edit_brush);
}

EditResult edit_fill_rect(Region *r, int x0, int y0, int x1, int y1, int terrain)
{
    if (!valid_terrain(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    bool any = false;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (region_in_bounds(x, y)) { r->terrain[y][x] = (uint8_t)terrain; any = true; }
    return any ? EDIT_OK : EDIT_ERR_BOUNDS;
}

EditResult edit_flood_fill(Region *r, int x, int y, int terrain)
{
    if (!valid_terrain(terrain)) return EDIT_ERR_UNKNOWN_TYPE;
    if (!region_in_bounds(x, y)) return EDIT_ERR_BOUNDS;
    int target = r->terrain[y][x];
    if (target == terrain) return EDIT_OK;

    static int16_t stack[REGION_W * REGION_H][2];
    int top = 0;
    stack[top][0] = (int16_t)x; stack[top][1] = (int16_t)y; top++;
    r->terrain[y][x] = (uint8_t)terrain;
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    while (top > 0) {
        top--;
        int px = stack[top][0], py = stack[top][1];
        for (int i = 0; i < 4; i++) {
            int nx = px + D[i][0], ny = py + D[i][1];
            if (region_in_bounds(nx, ny) && r->terrain[ny][nx] == target) {
                r->terrain[ny][nx] = (uint8_t)terrain; /* mark on push: each tile pushed once */
                stack[top][0] = (int16_t)nx; stack[top][1] = (int16_t)ny; top++;
            }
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
