/*
 * registry.h — the shared, authoritative meaning of every ASCII symbol.
 *
 * Generated from terrain.def / entities.def via X-macros. Everything that
 * needs to know what a glyph means (engine, renderer, save files, editor,
 * narrative director, LLM prompts) goes through these functions.
 */
#ifndef WORLD_REGISTRY_H
#define WORLD_REGISTRY_H

#include <stdbool.h>
#include <stdio.h>

/* ---- terrain ---------------------------------------------------------- */
enum { T_WALK = 1u << 0, T_OPAQUE = 1u << 1, T_WATER = 1u << 2, T_DOOR = 1u << 3 };

typedef enum {
#define TERRAIN(id, g, s, n, c, r, f, d) TER_##id,
#include "terrain.def"
#undef TERRAIN
    TER_COUNT
} TerrainId;

typedef struct {
    char glyph;
    const char *id;   /* stable machine name, e.g. "tall_grass" */
    const char *name; /* display name */
    int sheet_col, sheet_row;
    unsigned flags;
    const char *desc;
} TerrainDef;

extern const TerrainDef TERRAIN_DEFS[TER_COUNT];

/* ---- entities --------------------------------------------------------- */
enum { E_BLOCKS = 1u << 0 };

typedef enum { EC_PLAYER, EC_NPC, EC_CREATURE, EC_FEATURE, EC_ITEM, EC_COUNT } EntityClass;

typedef enum {
#define ENTITY(id, g, s, n, cls, c, r, f, d) ENT_##id,
#include "entities.def"
#undef ENTITY
    ENT_COUNT
} EntityTypeId;

typedef struct {
    char glyph;       /* class glyph (may be shared by several types) */
    const char *id;
    const char *name;
    EntityClass cls;
    int sheet_col, sheet_row;
    unsigned flags;
    const char *desc;
} EntityDef;

extern const EntityDef ENTITY_DEFS[ENT_COUNT];

/* ---- lookups (return -1 when not found) -------------------------------- */
int terrain_from_glyph(char glyph);
int terrain_from_id(const char *id);
int entity_from_glyph(char glyph); /* default (first) type for a class glyph */
int entity_from_id(const char *id);
/* Accepts a single glyph ("T") or an id ("tree"). */
int terrain_parse(const char *s);
int entity_parse(const char *s);

const char *entity_class_name(EntityClass c);

static inline bool terrain_walkable(int t) { return t >= 0 && t < TER_COUNT && (TERRAIN_DEFS[t].flags & T_WALK); }
static inline bool terrain_opaque(int t)   { return t >= 0 && t < TER_COUNT && (TERRAIN_DEFS[t].flags & T_OPAQUE); }

/* Sanity checks (unique terrain glyphs, no terrain/entity glyph collisions,
 * printable glyphs, unique ids). Returns false and fills err on failure. */
bool registry_check(char *err, size_t errcap);

/* Export the legend for humans / LLM prompts. json=false → readable text. */
void registry_write_legend(FILE *f, bool json);

#endif
