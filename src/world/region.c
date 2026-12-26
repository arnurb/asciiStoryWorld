#include "region.h"

#include <string.h>

#include "registry.h"

void region_init(Region *r, int fill_base)
{
    memset(r, 0, sizeof *r);
    strcpy(r->name, "Untitled region");
    strcpy(r->biome, "meadow");
    if (!terrain_is_base(fill_base)) fill_base = TER_DIRT;
    memset(r->base, fill_base, sizeof r->base);
    memset(r->feature, FEATURE_NONE, sizeof r->feature);
    r->spawn_x = REGION_W / 2;
    r->spawn_y = REGION_H / 2;
}

int region_entity_at(const Region *r, int x, int y)
{
    for (int i = r->n_entities - 1; i >= 0; i--)
        if (r->entities[i].x == x && r->entities[i].y == y) return i;
    return -1;
}

bool region_walkable(const Region *r, int x, int y)
{
    return region_in_bounds(x, y) && terrain_pair_walkable(r->base[y][x], r->feature[y][x]);
}

bool region_opaque(const Region *r, int x, int y)
{
    return !region_in_bounds(x, y) || terrain_pair_opaque(r->base[y][x], r->feature[y][x]);
}

bool region_passable(const Region *r, int x, int y)
{
    if (!region_walkable(r, x, y)) return false;
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        if (e->x == x && e->y == y && (ENTITY_DEFS[e->type].flags & E_BLOCKS)) return false;
    }
    return true;
}

char region_glyph_at(const Region *r, int x, int y, bool show_spawn)
{
    if (show_spawn && x == r->spawn_x && y == r->spawn_y) return ENTITY_DEFS[ENT_PLAYER].glyph;
    int e = region_entity_at(r, x, y);
    if (e >= 0) return ENTITY_DEFS[r->entities[e].type].glyph;
    int f = r->feature[y][x];
    if (terrain_is_feature(f)) return TERRAIN_DEFS[f].glyph;
    return TERRAIN_DEFS[r->base[y][x]].glyph;
}

int region_enforce_constraints(Region *r)
{
    int removed = 0;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++)
            if (!terrain_feature_allowed(r->feature[y][x], r->base[y][x])) {
                r->feature[y][x] = FEATURE_NONE;
                removed++;
            }
    return removed;
}
