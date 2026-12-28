/*
 * region_edit.h — the region EDITING API.
 *
 * Every change the level editor makes goes through these functions, and the
 * same functions are exposed as a text command language (edit_cmd.h). This is
 * deliberately the toolset a narrative director can use to author or modify
 * a region ("tool-use" style), as an alternative to emitting a whole REGION
 * document. Functions are pure data operations on a Region: no rendering, no
 * game rules, no validation of narrative sense.
 *
 * All functions return an EditResult; EDIT_OK == 0.
 */
#ifndef WORLD_REGION_EDIT_H
#define WORLD_REGION_EDIT_H

#include <stdint.h>

#include "region.h"
#include "registry.h"

typedef enum {
    EDIT_OK = 0,
    EDIT_ERR_BOUNDS,        /* coordinates outside the 50x50 region */
    EDIT_ERR_UNKNOWN_TYPE,  /* terrain / entity type not in the registry */
    EDIT_ERR_FULL,          /* REGION_MAX_ENTITIES reached */
    EDIT_ERR_NOT_FOUND,     /* no entity at that location */
    EDIT_ERR_TOO_LONG,      /* property string would overflow */
    EDIT_ERR_BAD_ARG,       /* malformed argument (e.g. unknown meta key) */
    EDIT_ERR_CONSTRAINT     /* feature not allowed on the base (allowed_on) */
} EditResult;

const char *edit_result_str(EditResult r);

/* ---- terrain ----------------------------------------------------------
 * `terrain` may be a BASE, COVER or FEATURE type; the layer is chosen
 * automatically from the type (use the erase functions to clear layers).
 *
 * Constraints (allowed_on in data/registry/terrain.csv) are always enforced:
 *  - a cover is never written onto a base that disallows it, and a feature
 *    never onto a surface that disallows it (those tiles are skipped; if every
 *    tile was refused the result is EDIT_ERR_CONSTRAINT);
 *  - writing a lower layer always succeeds and REPLACES what was there; any
 *    cover/feature that no longer fits is removed with it (cascade).
 */
EditResult edit_set_terrain(Region *r, int x, int y, int terrain);
/* Lowest-level write used by every tool: one in-bounds tile, layer from the
 * type, constraints + cascade applied. Returns false if refused. */
bool edit_put(Region *r, int x, int y, int terrain);
/* Square brush of the given radius (0 = single tile) centred on (cx,cy).
 * Out-of-bounds parts are clipped; returns BOUNDS only if fully outside. */
EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain);
/* Paint a straight line of brush stamps (used for mouse drags). */
EditResult edit_brush_line(Region *r, int x0, int y0, int x1, int y1, int radius, int terrain);
/* Filled rectangle, corners inclusive (any order). */
EditResult edit_fill_rect(Region *r, int x0, int y0, int x1, int y1, int terrain);
/* 4-connected flood fill over the contiguous area that matches the start
 * tile on the target layer AND every layer below it (so filling grass cover
 * stays on one kind of base, filling trees stays on one kind of surface). */
EditResult edit_flood_fill(Region *r, int x, int y, int terrain);

/* ---- rectangle replace ------------------------------------------------- */
#define TERRAIN_ANY (-1)
/* In the rectangle, on ONE layer, change every tile whose value matches
 * `from` into `to`.
 *   from: a type, TERRAIN_NONE (empty tiles) or TERRAIN_ANY (every tile).
 *   to:   a type, or TERRAIN_NONE to clear (cover/feature layers only).
 * The layer is that of `to` (or of `from` when to == TERRAIN_NONE); from and
 * to must be on the same layer. Constraints and cascade apply as for painting. */
EditResult edit_replace_rect(Region *r, int x0, int y0, int x1, int y1, int from, int to);

/* ---- erasing ------------------------------------------------------------ */
enum { ERASE_COVER = 1, ERASE_FEATURE = 2, ERASE_ENTITY = 4, ERASE_ALL = 7 };
/* Clear the selected layers (ERASE_* mask) in a square brush. The base layer
 * can't be erased (every tile has ground); paint another base instead. */
EditResult edit_erase(Region *r, int cx, int cy, int radius, unsigned layers);
/* Same over a rectangle, corners inclusive. */
EditResult edit_erase_rect(Region *r, int x0, int y0, int x1, int y1, unsigned layers);
/* Parse "cover,feature,entity" / "all" into an ERASE_* mask (0 on error). */
unsigned edit_erase_parse(const char *s);

/* ---- procedural tools ------------------------------------------------- */
#define NOISE_MAX_BANDS 16

typedef struct {
    int terrain;   /* a type of the target layer, or TERRAIN_NONE ("leave empty"; cover/feature only) */
    float weight;  /* relative share (0 = unused) */
} NoiseBand;

typedef struct {
    uint32_t seed;
    float scale;        /* approximate blob size in tiles (e.g. 12) */
    int octaves;        /* detail layers (1..8), default 3 */
    float persistence;  /* amplitude falloff per octave, default 0.5 */
    int n_bands;
    NoiseBand bands[NOISE_MAX_BANDS]; /* ordered low -> high noise value */
} NoiseParams;

void noise_params_default(NoiseParams *np, TerrainLayer layer);

/* Regenerate one terrain layer from fractal Perlin noise.
 *
 * Bands are ordered from lowest to highest noise value, so neighbouring bands
 * blend (water, sand, dirt, stone / none, grass, tall_grass, tree). Weights are
 * shares, quantile-based (weights 1:1 give exactly half each).
 *  - LAYER_BASE: repaints every tile; weights are shares of the whole map.
 *  - LAYER_COVER / LAYER_FEATURE: each kind of ground below (base for cover,
 *    surface for features) is filled separately: only bands allowed on it
 *    compete, and weights are shares of THAT ground. Empty tiles and tiles
 *    holding any natural (T_SCATTER) type are regenerated — so a type left out
 *    of the bands disappears — while built things (floors, tilled soil, walls,
 *    doors, bridges) survive a re-roll.
 * Upper layers that no longer fit are removed afterwards. Deterministic per seed. */
EditResult edit_noise(Region *r, TerrainLayer layer, const NoiseParams *np);

/* ---- entities --------------------------------------------------------- */
/* Place an entity, replacing any entity already on that tile. Placing the
 * PLAYER type moves the region's spawn point instead. props may be NULL. */
EditResult edit_place_entity(Region *r, int type, int x, int y, const char *props);
EditResult edit_remove_entity_at(Region *r, int x, int y);
EditResult edit_move_entity(Region *r, int from_x, int from_y, int to_x, int to_y);
/* Set or (with empty value) clear a property on the entity at (x,y). */
EditResult edit_set_entity_prop(Region *r, int x, int y, const char *key, const char *value);

/* ---- region metadata -------------------------------------------------- */
EditResult edit_set_spawn(Region *r, int x, int y);
/* key: "name", "biome" or "description" */
EditResult edit_set_meta(Region *r, const char *key, const char *value);

#endif
