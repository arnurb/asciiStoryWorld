/*
 * region.h — one 50x50 region: a terrain layer plus a separate entity layer.
 *
 * Plain data, fixed size, no pointers: a Region can be copied with memcpy
 * (used for editor undo and for play-testing on a scratch copy).
 */
#ifndef WORLD_REGION_H
#define WORLD_REGION_H

#include <stdbool.h>
#include <stdint.h>

#define REGION_W 50
#define REGION_H 50
#define REGION_MAX_ENTITIES 512
#define ENTITY_PROPS_CAP 384

typedef struct {
    uint16_t type;                 /* EntityTypeId */
    int16_t x, y;
    char props[ENTITY_PROPS_CAP];  /* key="value" pairs, e.g. name="Old Gardener" tag="opp3" */
} Entity;

typedef struct {
    char name[64];
    char biome[32];
    char description[256];
    uint8_t terrain[REGION_H][REGION_W]; /* TerrainId */
    int spawn_x, spawn_y;                /* player start (-1 if none) */
    int n_entities;
    Entity entities[REGION_MAX_ENTITIES];
} Region;

/* Reset to a blank region filled with `fill` terrain, no entities, spawn at centre. */
void region_init(Region *r, int fill_terrain);

static inline bool region_in_bounds(int x, int y)
{
    return x >= 0 && y >= 0 && x < REGION_W && y < REGION_H;
}

/* Index of the top-most entity at (x,y), or -1. */
int region_entity_at(const Region *r, int x, int y);

/* True if the tile can be entered: walkable terrain and no blocking entity. */
bool region_passable(const Region *r, int x, int y);

/* The glyph shown at (x,y) in the combined ASCII view: entity glyph if any,
 * else terrain glyph. */
char region_glyph_at(const Region *r, int x, int y, bool show_spawn);

#endif
