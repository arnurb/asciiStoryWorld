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
 * `terrain` may be a BASE type (writes the base layer), a FEATURE type
 * (writes the feature layer, base untouched) or FEATURE_NONE (clears the
 * feature layer). The layer is chosen automatically from the type.
 *
 * Constraints (allowed_on in terrain.def) are always enforced: a feature is
 * never written onto a base that disallows it (those tiles are skipped; if
 * every tile was refused the result is EDIT_ERR_CONSTRAINT), and writing a
 * base removes any feature that is not allowed on the new base.
 */
EditResult edit_set_terrain(Region *r, int x, int y, int terrain);
/* Square brush of the given radius (0 = single tile) centred on (cx,cy).
 * Out-of-bounds parts are clipped; returns BOUNDS only if fully outside. */
EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain);
/* Paint a straight line of brush stamps (used for mouse drags). */
EditResult edit_brush_line(Region *r, int x0, int y0, int x1, int y1, int radius, int terrain);
/* Filled rectangle, corners inclusive (any order). */
EditResult edit_fill_rect(Region *r, int x0, int y0, int x1, int y1, int terrain);
/* 4-connected flood fill. Base type: fills the contiguous area of the same
 * base. Feature type / FEATURE_NONE: fills the contiguous area that has the
 * same feature AND the same base (so "fill this meadow with tall grass"
 * stops at water). */
EditResult edit_flood_fill(Region *r, int x, int y, int terrain);

/* ---- procedural tools ------------------------------------------------- */
#define NOISE_MAX_BANDS 16

typedef struct {
    int terrain;   /* base noise: a BASE type; feature noise: a FEATURE type or FEATURE_NONE */
    float weight;  /* relative share of the map (0 = unused) */
} NoiseBand;

typedef struct {
    uint32_t seed;
    float scale;        /* approximate blob size in tiles (e.g. 12) */
    int octaves;        /* detail layers (1..8), default 4 */
    float persistence;  /* amplitude falloff per octave, default 0.5 */
    int n_bands;
    NoiseBand bands[NOISE_MAX_BANDS]; /* ordered low -> high noise value */
} NoiseParams;

void noise_params_default(NoiseParams *np);
void feature_noise_params_default(NoiseParams *np);

/* Repaint the ENTIRE base layer from fractal Perlin noise. Bands are ordered
 * from lowest to highest noise value (think elevation: water, sand, grass,
 * stone) and each band covers a share of the map proportional to its weight
 * (quantile-based, so weights 1:1 give exactly half the map each). Entities
 * are untouched; features survive unless their new base disallows them.
 * Deterministic for a given seed. */
EditResult edit_noise_base(Region *r, const NoiseParams *np);

/* Scatter features from fractal Perlin noise, respecting allowed_on.
 * Bands are features or FEATURE_NONE ("leave empty"), ordered low -> high so
 * neighbouring bands blend (e.g. none, grass, tall_grass, tree = meadow
 * thickening into forest). Each base terrain is filled independently: only
 * bands allowed on it compete, and weights are its share of THAT base.
 * Only empty tiles and tiles holding a listed feature are regenerated, so
 * hand-placed walls, doors, bridges etc. survive a re-roll. */
EditResult edit_noise_features(Region *r, const NoiseParams *np);

/* ---- entities --------------------------------------------------------- */
/* Place an entity, replacing any entity already on that tile. Placing the
 * PLAYER type moves the region's spawn point instead. props may be NULL. */
EditResult edit_place_entity(Region *r, int type, int x, int y, const char *props);
EditResult edit_remove_entity_at(Region *r, int x, int y);
/* Remove every entity within the brush square. */
EditResult edit_erase_entities(Region *r, int cx, int cy, int radius);
EditResult edit_move_entity(Region *r, int from_x, int from_y, int to_x, int to_y);
/* Set or (with empty value) clear a property on the entity at (x,y). */
EditResult edit_set_entity_prop(Region *r, int x, int y, const char *key, const char *value);

/* ---- region metadata -------------------------------------------------- */
EditResult edit_set_spawn(Region *r, int x, int y);
/* key: "name", "biome" or "description" */
EditResult edit_set_meta(Region *r, const char *key, const char *value);

#endif
