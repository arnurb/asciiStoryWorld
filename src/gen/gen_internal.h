/*
 * gen_internal.h — helpers shared by the generation tools in src/gen/.
 * Not part of the public API (that is gen.h).
 */
#ifndef GEN_INTERNAL_H
#define GEN_INTERNAL_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../core/util.h"
#include "../world/registry.h"
#include "gen.h"

#define IMIN(a, b) ((a) < (b) ? (a) : (b))
#define IMAX(a, b) ((a) > (b) ? (a) : (b))

/* Deterministic randomness: every tool derives its stream from a seed. */
static inline uint32_t seed_init(uint32_t seed) { return seed * 2654435761u + 0x9E3779B9u; }
static inline float frand(uint32_t *s) { return (float)(rng_next(s) % 1000000u) / 1000000.0f; }
static inline int irand(uint32_t *s, int lo, int hi) { return hi <= lo ? lo : lo + (int)(rng_next(s) % (uint32_t)(hi - lo + 1)); }

static inline void order_rect(int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 > *x1) { int t = *x0; *x0 = *x1; *x1 = t; }
    if (*y0 > *y1) { int t = *y0; *y0 = *y1; *y1 = t; }
}

static inline bool blocks_move(const Region *r, int x, int y) { return !region_walkable(r, x, y); }

static inline bool is_liquid(int t) { return t == TER_WATER || t == TER_DEEP_WATER || t == TER_LAVA; }

/* A barrier feature: blocks movement and isn't a door or gate (every wall,
 * window, broken wall, fence, hedge, cliff and rock wall in the registry). */
static inline bool is_wallish(int f)
{
    return terrain_is_feature(f) && !(TERRAIN_DEFS[f].flags & (T_WALK | T_DOOR));
}

#endif
