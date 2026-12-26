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

/* ---- terrain (two layers: BASE and FEATURE) --------------------------- */
enum { T_WALK = 1u << 0, T_OPAQUE = 1u << 1, T_WATER = 1u << 2, T_DOOR = 1u << 3,
       T_SPAN = 1u << 4, T_HAZARD = 1u << 5, T_SCATTER = 1u << 6 };

typedef enum { LAYER_BASE, LAYER_FEATURE } TerrainLayer;

/* All base types come first, then all feature types. */
typedef enum {
#define BASE(id, ...) TER_##id,
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef FEATURE
    TER_BASE_END,
    TER_FEATURE_FIRST = TER_BASE_END - 1, /* placeholder so the next value == TER_BASE_END */
#define BASE(id, ...)
#define FEATURE(id, ...) TER_##id,
#include "terrain.def"
#undef BASE
#undef FEATURE
    TER_COUNT
} TerrainId;

#define TER_BASE_COUNT ((int)TER_BASE_END)
/* Value stored in a tile's feature slot when it has no feature. Also
 * accepted by the editing API as "clear the feature layer". */
#define FEATURE_NONE 255

typedef struct { unsigned char r, g, b, a; } Rgba;

typedef struct {
    char glyph;
    const char *id;   /* stable machine name, e.g. "tall_grass" */
    const char *name; /* display name */
    TerrainLayer layer;
    int sheet_col, sheet_row; /* sprite, sheet_col < 0 = none */
    Rgba bg;                  /* base: ground colour; feature: optional cover fill (a > 0) */
    unsigned allowed;         /* feature: bitmask of base TerrainIds it may sit on */
    unsigned flags;
    const char *desc;
} TerrainDef;

extern const TerrainDef TERRAIN_DEFS[TER_COUNT];

static inline int terrain_is_base(int t)    { return t >= 0 && t < TER_BASE_COUNT; }
static inline int terrain_is_feature(int t) { return t >= TER_BASE_COUNT && t < TER_COUNT; }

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
/* Accepts a single glyph ("T") or an id ("tree"). "none" -> FEATURE_NONE. */
int terrain_parse(const char *s);
int entity_parse(const char *s);

const char *entity_class_name(EntityClass c);

/* May this feature sit on this base? FEATURE_NONE is allowed everywhere. */
bool terrain_feature_allowed(int feature, int base);
/* Human/LLM-readable list of the bases a feature allows, e.g. "dirt, sand". */
void terrain_allowed_str(int feature, char *out, size_t cap);

/* Combined rules for a (base, feature) pair; feature may be FEATURE_NONE. */
bool terrain_pair_walkable(int base, int feature);
bool terrain_pair_opaque(int base, int feature);

/* Sanity checks (unique terrain glyphs, no terrain/entity glyph collisions,
 * printable glyphs, unique ids). Returns false and fills err on failure. */
bool registry_check(char *err, size_t errcap);

/* Export the legend for humans / LLM prompts. json=false → readable text. */
void registry_write_legend(FILE *f, bool json);

#endif
