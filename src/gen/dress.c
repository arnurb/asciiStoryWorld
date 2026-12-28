/* dress.c — Dressing rooms with objects by placement hint; mirroring an area. */
#include "gen_internal.h"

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
    x0 = IMAX(x0, 0); y0 = IMAX(y0, 0); x1 = IMIN(x1, REGION_W - 1); y1 = IMIN(y1, REGION_H - 1);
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
