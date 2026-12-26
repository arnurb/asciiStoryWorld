/*
 * map_view.h — draw a window of a Region as tiles or raw ASCII.
 * Read-only with respect to the world; shared by editor and play modes.
 */
#ifndef RENDER_MAP_VIEW_H
#define RENDER_MAP_VIEW_H

#include <stdbool.h>

#include "../world/region.h"
#include "gfx.h"

typedef struct {
    int view_x, view_y;     /* top-left region tile of the view */
    int view_w, view_h;     /* size of the view in tiles */
    int screen_x, screen_y; /* top-left on screen (logical px) */
    int tile_px;            /* on-screen size of a tile */
    bool ascii;             /* raw ASCII glyphs instead of sprites */
    bool show_spawn;        /* draw '@' at the region spawn point */
    bool grid;              /* faint grid lines (editor) */
    int player_x, player_y; /* draw the player here (-1 = none) */
} MapView;

void map_view_draw(Gfx *g, const Region *r, const MapView *v);

/* Convert a screen pixel to a region tile; false if outside the view. */
bool map_view_pick(const MapView *v, int sx, int sy, int *tx, int *ty);

#endif
