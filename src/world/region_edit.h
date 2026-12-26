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

#include "region.h"

typedef enum {
    EDIT_OK = 0,
    EDIT_ERR_BOUNDS,        /* coordinates outside the 50x50 region */
    EDIT_ERR_UNKNOWN_TYPE,  /* terrain / entity type not in the registry */
    EDIT_ERR_FULL,          /* REGION_MAX_ENTITIES reached */
    EDIT_ERR_NOT_FOUND,     /* no entity at that location */
    EDIT_ERR_TOO_LONG,      /* property string would overflow */
    EDIT_ERR_BAD_ARG        /* malformed argument (e.g. unknown meta key) */
} EditResult;

const char *edit_result_str(EditResult r);

/* ---- terrain ---------------------------------------------------------- */
EditResult edit_set_terrain(Region *r, int x, int y, int terrain);
/* Square brush of the given radius (0 = single tile) centred on (cx,cy).
 * Out-of-bounds parts are clipped; returns BOUNDS only if fully outside. */
EditResult edit_brush(Region *r, int cx, int cy, int radius, int terrain);
/* Paint a straight line of brush stamps (used for mouse drags). */
EditResult edit_brush_line(Region *r, int x0, int y0, int x1, int y1, int radius, int terrain);
/* Filled rectangle, corners inclusive (any order). */
EditResult edit_fill_rect(Region *r, int x0, int y0, int x1, int y1, int terrain);
/* 4-connected flood fill of the contiguous same-terrain area at (x,y). */
EditResult edit_flood_fill(Region *r, int x, int y, int terrain);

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
