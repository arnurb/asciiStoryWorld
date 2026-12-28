/*
 * gen_tools.h — intention-level generation tools ("composites").
 *
 * One level above the primitive edit API: each tool takes an intention
 * ("a river from here to there with two crossings", "a stone house with the
 * door facing the road") and writes many tiles through edit_put, so the
 * placement rules (allowed_on + cascade) always hold. All tools are
 * deterministic for a given seed and are exposed in the command language
 * (edit_cmd.h) and the level editor's Tools panel.
 */
#ifndef WORLD_GEN_TOOLS_H
#define WORLD_GEN_TOOLS_H

#include <stdbool.h>
#include <stdint.h>

#include "region.h"
#include "region_edit.h"

/* ---- named noise fields ------------------------------------------------ */
#define GEN_MAX_FIELDS 8
/* Compute a fractal Perlin field in [0,1] (stretched) and store it by name
 * (replacing a field of the same name). Returns its index, or -1. */
int gen_field(const char *name, float scale, int octaves, uint32_t seed);
int gen_field_find(const char *name);
float gen_field_at(int field, int x, int y);

/* ---- area filters (shared by bands / scatter) --------------------------- */
#define GEN_FILTER_MAX_ON 8
typedef struct {
    int shape;                    /* 0 all, 1 rect, 2 disk */
    int x0, y0, x1, y1;           /* rect, inclusive */
    int cx, cy, r;                /* disk */
    int n_on, on[GEN_FILTER_MAX_ON]; /* tile must have one of these terrains on any layer */
    int field;                    /* -1 none */
    float lo, hi;                 /* field value range */
    int fade;                     /* bands: taper the field towards the area's inner edges over N tiles */
} GenFilter;

void gen_filter_init(GenFilter *f);
bool gen_filter_match(const Region *r, const GenFilter *f, int x, int y);

#define GEN_KEEP (-2) /* band value: leave the tile alone */

/* Assign terrain by field value: band i covers values <= th[i] (ascending).
 * With flt->fade = N the field is lowered near the edges of the in= area
 * (not at map borders), so high bands taper out instead of ending in a straight line. */
EditResult gen_bands(Region *r, int field, const float *th, const int *types, int n, const GenFilter *flt);

/* Scatter a terrain type or entity type with probability per tile, under a
 * filter, with optional minimum spacing / maximum count. */
EditResult gen_scatter(Region *r, int type, bool is_entity, float prob, const GenFilter *flt, int spacing, int max,
                       uint32_t seed, int *placed);

/* ---- linear features --------------------------------------------------- */
/* Path through n points (xy pairs): meanders by `wobble` tiles, round brush
 * for width >= 2. type may be -1 (only clear/wear) or any terrain — use
 * water/deep_water/lava for rivers (liquids wash features away). clear:
 * remove features along it; wear: remove cover; bank: terrain for the edges
 * (bank_width tiles), or -1. No bridges are added (use connect). */
EditResult gen_path(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
                    int bank, int bank_width, uint32_t seed);
/* routed: each segment follows the shortest way around obstacles (deep water,
 * lava, walls, hedges, fences, cliffs, blocking objects) instead of a straight line. */
EditResult gen_path_ex(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
                       int bank, int bank_width, bool routed, uint32_t seed);

/* Trails from (fx,fy) to the middle of each listed edge ("nsew"). */
EditResult gen_exits(Region *r, const char *sides, int fx, int fy, int type, int width, int wobble, uint32_t seed);

/* ---- shapes ------------------------------------------------------------- */
/* Ragged disk: radius modulated around the circle by `jitter` (0..1). */
EditResult gen_blob(Region *r, int cx, int cy, int radius, int type, float jitter, uint32_t seed);
/* Circle outline (midpoint algorithm) with `gaps` evenly spaced openings. */
EditResult gen_ring(Region *r, int cx, int cy, int radius, int type, int gaps, uint32_t seed);
/* Rectangle outline. */
EditResult gen_frame(Region *r, int x0, int y0, int x1, int y1, int type);
/* Outline of the contiguous area at (x,y) (all layers match; any liquid counts
 * as one area, so a pool with a deep centre is one pool). mode 0 = inner edge,
 * 1 = ring just outside, 2 = auto (inner, or outside if the material can't
 * stand on the edge, e.g. a wall around water). */
EditResult gen_outline(Region *r, int x, int y, int type, int mode);

/* ---- structures --------------------------------------------------------- */
typedef enum { DOOR_AUTO = 0, DOOR_N, DOOR_S, DOOR_E, DOOR_W, DOOR_NONE } DoorSide;
DoorSide gen_door_side_parse(const char *s); /* -1 on error */

/* Footprints: union of rectangles (kind 0) and circles (kind 1). */
typedef struct { int kind; int x0, y0, x1, y1; int cx, cy, r; } GenShape;
#define GEN_MAX_SHAPES 8
/* Fill `out` with a footprint preset inside the box: rect, L, T, U, cross, round
 * (orientation chosen from the seed). */
void gen_shape_preset(GenShape *out, int *n, int x0, int y0, int x1, int y1, const char *preset, uint32_t seed);

/* Building on any footprint: floor inside, walls traced around the outline,
 * a door where the outside is best (auto) or on a given side, windows on
 * straight wall runs. Returns EDIT_ERR_CONSTRAINT (see gen_last_error) if a
 * wall tile could not be placed (e.g. footprint over water). */
EditResult gen_building_shapes(Region *r, const GenShape *shapes, int n, int wall, int floor, DoorSide door,
                               bool locked, int windows, uint32_t seed, int *door_x, int *door_y);
EditResult gen_building(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, DoorSide door, bool locked,
                        int windows, uint32_t seed, int *door_x, int *door_y);
/* Full form: window_type overrides the window feature (e.g. stained glass);
 * join adds a door through each wall shared with a neighbouring indoor room.
 * Roads that ran into the footprint always get a doorway where they meet a wall. */
EditResult gen_building_ex(Region *r, const GenShape *shapes, int n, int wall, int floor, DoorSide door, bool locked,
                           int windows, int window_type, bool join, uint32_t seed, int *door_x, int *door_y);

/* Interior wall along a line (4-connected) with `doors` doors where both sides are open. */
EditResult gen_partition(Region *r, int x0, int y0, int x1, int y1, int wall, int doors, uint32_t seed);

/* Decoration: place each item `count` times in the area, at a placement hint.
 * Never blocks a door or cuts the area's free floor in two. */
typedef enum { DRESS_ANY = 0, DRESS_WALL, DRESS_CENTER, DRESS_CORNER, DRESS_NEAR, DRESS_ROWS } DressWhere;
typedef struct { int type; int count; DressWhere where; int near_type; } DressItem;
DressWhere gen_dress_where_parse(const char *s); /* -1 on error */
EditResult gen_dress(Region *r, int x0, int y0, int x1, int y1, const DressItem *items, int n, uint32_t seed, int *placed);

/* Mirror the first half of the area onto the second: axis 'x' (left->right), 'y' (top->bottom), 'b' both. */
EditResult gen_mirror(Region *r, int x0, int y0, int x1, int y1, char axis);
/* Make every walkable area of >= min_area tiles reachable from the spawn by the
 * cheapest breaches (wall->door, fence->gate, hedge/cliff->gap, deep water->bridge),
 * and clear blocking objects in front of doors. Returns the number of changes. */
int gen_connect(Region *r, int min_area);

/* Last detailed error message from a generation tool (may be empty). */
extern char gen_last_error[160];

/* Decayed walls: wall tiles become broken walls, rubble or gaps; rubble inside. */
EditResult gen_ruin(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float decay, uint32_t seed);

/* Labyrinth filling the rectangle; one entrance on the border placed as far
 * (in maze steps) from the central goal cell as possible. Returns goal and
 * entrance positions. entrance: DOOR_AUTO or a side. */
EditResult gen_maze(Region *r, int x0, int y0, int x1, int y1, int cell, int wall, int floor, float braid,
                    DoorSide entrance, uint32_t seed, int *goal_x, int *goal_y, int *ent_x, int *ent_y);

/* Cave system by cellular automata in the rectangle; keeps the largest open
 * area connected, fills the rest. */
EditResult gen_cave(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, float fill, int steps,
                    uint32_t seed);

/* ---- validation -------------------------------------------------------- */
typedef struct {
    int walkable, reachable;     /* tiles */
    int unreachable_entities;
    char first_unreachable[96];
    int unreachable_areas, largest_area, area_x, area_y; /* walkable pockets (>= 4 tiles) you can't reach */
    int blocked_doors;                                   /* doors with a plant or object right in front */
    bool spawn_ok;
} ValidateReport;
void gen_validate(const Region *r, ValidateReport *rep);
/* One-paragraph human/LLM-readable summary. */
void gen_validate_text(const Region *r, char *out, size_t cap);

#endif
