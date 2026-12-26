/*
 * region.h — one 50x50 region with three layers:
 *   base[y][x]     ground terrain (always set)
 *   feature[y][x]  terrain feature on top, or FEATURE_NONE
 *   entities       NPCs, creatures, objects, items (sparse list)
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
    uint8_t base[REGION_H][REGION_W];    /* TerrainId of a BASE type */
    uint8_t feature[REGION_H][REGION_W]; /* TerrainId of a FEATURE type, or FEATURE_NONE */
    int spawn_x, spawn_y;                /* player start (-1 if none) */
    int n_entities;
    Entity entities[REGION_MAX_ENTITIES];
} Region;

/* Reset to a blank region: all base = fill_base, no features, no entities,
 * spawn at centre. */
void region_init(Region *r, int fill_base);

static inline bool region_in_bounds(int x, int y)
{
    return x >= 0 && y >= 0 && x < REGION_W && y < REGION_H;
}

/* Index of the top-most entity at (x,y), or -1. */
int region_entity_at(const Region *r, int x, int y);

/* Terrain-only walkability / sight rules (base + feature combined). */
bool region_walkable(const Region *r, int x, int y);
bool region_opaque(const Region *r, int x, int y);
/* True if the tile can be entered: walkable terrain and no blocking entity. */
bool region_passable(const Region *r, int x, int y);

/* Remove every feature that is not allowed on its base (see allowed_on in
 * terrain.def). Returns the number of features removed. */
int region_enforce_constraints(Region *r);

/* The glyph shown at (x,y) in the combined ASCII view: entity glyph if any,
 * else feature glyph, else base glyph. */
char region_glyph_at(const Region *r, int x, int y, bool show_spawn);

#endif
