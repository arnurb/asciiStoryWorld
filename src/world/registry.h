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

/* ---- terrain (three layers: BASE, COVER, FEATURE) ---------------------- */
enum { T_WALK = 1u << 0, T_OPAQUE = 1u << 1, T_WATER = 1u << 2, T_DOOR = 1u << 3,
       T_SPAN = 1u << 4, T_HAZARD = 1u << 5, T_SCATTER = 1u << 6, T_DENSE = 1u << 7 };

/* A sprite reference: sheet 0 = 1-bit pack, 1 = Kenney RPG, 2 = Kenney caves,
 * 3 = generated (see terrain.def). sheet < 0 = no sprite. */
typedef struct { signed char sheet; short col, row; } Spr;
#define SPR(s, c, r) { (s), (c), (r) }
#define SHEET_COUNT 4

typedef enum { LAYER_BASE, LAYER_COVER, LAYER_FEATURE, LAYER_TERRAIN_COUNT } TerrainLayer;

/* All base types come first, then all cover types, then all feature types. */
typedef enum {
#define BASE(id, ...) TER_##id,
#define COVER(id, ...)
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
    TER_BASE_END,
    TER__COVER_START = TER_BASE_END - 1, /* so the first cover == TER_BASE_END */
#define BASE(id, ...)
#define COVER(id, ...) TER_##id,
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
    TER_COVER_END,
    TER__FEATURE_START = TER_COVER_END - 1,
#define BASE(id, ...)
#define COVER(id, ...)
#define FEATURE(id, ...) TER_##id,
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
    TER_COUNT
} TerrainId;

#define TER_BASE_COUNT ((int)TER_BASE_END)
/* Value stored in a cover/feature slot when the tile has nothing there. */
#define TERRAIN_NONE 255
#define FEATURE_NONE TERRAIN_NONE /* legacy alias */

typedef struct { unsigned char r, g, b, a; } Rgba;

typedef struct {
    char glyph;       /* class glyph (shared by the types of a class) */
    char sub;         /* letter naming the type within its class */
    const char *id;   /* stable machine name, e.g. "tall_grass" */
    const char *name; /* display name */
    TerrainLayer layer;
    Spr spr;
    Rgba bg;                  /* representative colour; cover: a > 0 = opaque floor */
    unsigned allowed;         /* cover: bitmask of bases; feature: bitmask of surfaces (base or cover ids) */
    unsigned flags;
    const char *desc;
} TerrainDef;

extern const TerrainDef TERRAIN_DEFS[TER_COUNT];

static inline int terrain_is_base(int t)    { return t >= 0 && t < TER_BASE_END; }
static inline int terrain_is_cover(int t)   { return t >= TER_BASE_END && t < TER_COVER_END; }
static inline int terrain_is_feature(int t) { return t >= TER_COVER_END && t < TER_COUNT; }
/* Layer of a terrain type, or -1 for TERRAIN_NONE / invalid. */
int terrain_layer(int t);
const char *terrain_layer_name(int layer);

/* ---- entities --------------------------------------------------------- */
enum { E_BLOCKS = 1u << 0 };

typedef enum { EC_PLAYER, EC_NPC, EC_CREATURE, EC_FEATURE, EC_ITEM, EC_COUNT } EntityClass;

typedef enum {
#define ENTITY(id, ...) ENT_##id,
#include "entities.def"
#undef ENTITY
    ENT_COUNT
} EntityTypeId;

typedef struct {
    char glyph;       /* class glyph (may be shared by several types) */
    const char *id;
    const char *name;
    EntityClass cls;
    Spr spr;
    unsigned flags;
    const char *desc;
} EntityDef;

extern const EntityDef ENTITY_DEFS[ENT_COUNT];

/* Visual variants of a terrain type (variants.def), not including its main
 * sprite. Returns the count and sets *out to the array (may be 0). */
int terrain_variants(int t, const Spr **out);
/* Sprite to draw for terrain t at (x,y): main sprite or a variant, chosen by
 * a hash of the position. */
Spr terrain_sprite_at(int t, int x, int y);
/* Sprite for an entity type at (x,y): main sprite or a variant (variants.def). */
Spr entity_sprite_at(int e, int x, int y);
/* Deterministic per-tile hash (used for variants and colour jitter). */
unsigned tile_hash(int x, int y, unsigned salt);

/* ---- lookups (return -1 when not found) -------------------------------- */
int terrain_from_glyph(char glyph); /* class default (first type with that glyph) */
int terrain_from_class(char glyph, char sub); /* exact type in a class, -1 if none */
bool terrain_is_class_default(int t);
int terrain_from_id(const char *id);
int entity_from_glyph(char glyph); /* default (first) type for a class glyph */
int entity_from_id(const char *id);
/* Accepts a single glyph ("T") or an id ("tree"). "none" -> TERRAIN_NONE. */
int terrain_parse(const char *s);
int entity_parse(const char *s);

const char *entity_class_name(EntityClass c);

/* The surface something stands on: the cover if present, else the base. */
static inline int terrain_surface(int base, int cover) { return terrain_is_cover(cover) ? cover : base; }

/* May a cover lie on this base? TERRAIN_NONE is allowed everywhere. */
bool terrain_cover_allowed(int cover, int base);
/* May a feature stand on this (base, cover) stack? Its allowed_on must list
 * the base AND, if present, the cover — so a tree needs dirt underneath even
 * when grass or moss lies on top, and never stands on moss over stone. */
bool terrain_feature_allowed(int feature, int base, int cover);
/* Human/LLM-readable list of what a cover/feature may sit on, e.g. "grass, dirt". */
void terrain_allowed_str(int t, char *out, size_t cap);

/* Combined rules for a stack; cover/feature may be TERRAIN_NONE. */
bool terrain_stack_walkable(int base, int cover, int feature);
bool terrain_stack_opaque(int base, int cover, int feature);

/* Sanity checks (unique terrain glyphs, no terrain/entity glyph collisions,
 * printable glyphs, unique ids). Returns false and fills err on failure. */
bool registry_check(char *err, size_t errcap);

/* Export the legend for humans / LLM prompts. json=false → readable text. */
void registry_write_legend(FILE *f, bool json);

#endif
