/* connect.c — connect (make every area reachable with the cheapest openings) and validate. */
#include "gen_internal.h"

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
