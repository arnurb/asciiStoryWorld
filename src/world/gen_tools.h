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
} GenFilter;

void gen_filter_init(GenFilter *f);
bool gen_filter_match(const Region *r, const GenFilter *f, int x, int y);

#define GEN_KEEP (-2) /* band value: leave the tile alone */

/* Assign terrain by field value: band i covers values <= th[i] (ascending). */
EditResult gen_bands(Region *r, int field, const float *th, const int *types, int n, const GenFilter *flt);

/* Scatter a terrain type or entity type with probability per tile, under a
 * filter, with optional minimum spacing / maximum count. */
EditResult gen_scatter(Region *r, int type, bool is_entity, float prob, const GenFilter *flt, int spacing, int max,
                       uint32_t seed, int *placed);

/* ---- linear features --------------------------------------------------- */
/* Meandering river. kind: water / deep_water / lava (base). bank: base or
 * cover type for the banks, or -1. crossings: bridges laid across the river
 * at evenly spaced points, each spanning until land. */
EditResult gen_river(Region *r, int x0, int y0, int x1, int y1, int width, int wobble, int kind, int bank,
                     int bank_width, int crossings, uint32_t seed);

/* Polyline path through n points (xy pairs). type may be -1 (only clear/wear).
 * clear: remove features along the path; wear: remove cover along it. */
EditResult gen_path(Region *r, const int *pts, int n, int type, int width, int wobble, bool clear, bool wear,
                    uint32_t seed);

/* Trails from (fx,fy) to the middle of each listed edge ("nsew"). */
EditResult gen_exits(Region *r, const char *sides, int fx, int fy, int type, int width, int wobble, uint32_t seed);

/* ---- shapes ------------------------------------------------------------- */
/* Ragged disk: radius modulated around the circle by `jitter` (0..1). */
EditResult gen_blob(Region *r, int cx, int cy, int radius, int type, float jitter, uint32_t seed);
/* Circle outline (midpoint algorithm) with `gaps` evenly spaced openings. */
EditResult gen_ring(Region *r, int cx, int cy, int radius, int type, int gaps, uint32_t seed);
/* Rectangle outline. */
EditResult gen_frame(Region *r, int x0, int y0, int x1, int y1, int type);
/* Outline of the contiguous area that matches (x,y) on every layer: inner
 * edge (default) or the ring just outside it (outer). */
EditResult gen_frame_region(Region *r, int x, int y, int type, bool outer);

/* ---- structures --------------------------------------------------------- */
typedef enum { DOOR_AUTO = 0, DOOR_N, DOOR_S, DOOR_E, DOOR_W, DOOR_NONE } DoorSide;
DoorSide gen_door_side_parse(const char *s); /* -1 on error */

/* Furniture presets for interiors. */
typedef enum { FURN_NONE = 0, FURN_HOUSE, FURN_TAVERN, FURN_LIBRARY, FURN_SMITHY, FURN_STORAGE, FURN_BARRACKS,
               FURN_THRONE, FURN_KITCHEN, FURN_SHRINE, FURN_AUTO, FURN_COUNT } FurnishPreset;
FurnishPreset gen_furnish_parse(const char *s); /* -1 on error */
const char *gen_furnish_name(FurnishPreset p);

/* Single-room building. Door side auto = facing open ground / paths / the map
 * centre, never straight into another wall. windows = number of windows. */
EditResult gen_building(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, DoorSide door, bool locked,
                        int windows, FurnishPreset furnish, uint32_t seed, int *door_x, int *door_y);

/* Multi-room building: recursive subdivision into rooms >= min_room, interior
 * doors connecting every split, one outer door (auto-oriented), optional
 * per-room furnishing (auto chooses presets by room size). Returns room count. */
int gen_floorplan(Region *r, int x0, int y0, int x1, int y1, int wall, int floor, int min_room, DoorSide door,
                  FurnishPreset furnish, uint32_t seed);

/* Place furniture of a preset inside the rectangle (interior tiles). */
EditResult gen_furnish(Region *r, int x0, int y0, int x1, int y1, FurnishPreset preset, uint32_t seed);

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
    bool spawn_ok;
} ValidateReport;
void gen_validate(const Region *r, ValidateReport *rep);
/* One-paragraph human/LLM-readable summary. */
void gen_validate_text(const Region *r, char *out, size_t cap);

#endif
