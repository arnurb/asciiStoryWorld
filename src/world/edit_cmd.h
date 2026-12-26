/*
 * edit_cmd.h — text command language over the region editing API.
 *
 * One command per line; designed to be emitted by a narrative director / LLM
 * as "tool calls", or written by hand. Terrain/entity arguments accept either
 * a glyph ("T") or an id ("tree"). Lines starting with '#' are comments.
 * Terrain commands write the layer implied by the type: base types change the
 * ground, feature types change the feature layer, `none` clears features.
 *
 *   terrain <x> <y> <terrain>                 set one tile
 *   brush   <x> <y> <radius> <terrain>        square brush (radius 0 = 1 tile)
 *   line    <x0> <y0> <x1> <y1> <radius> <terrain>
 *   rect    <x0> <y0> <x1> <y1> <terrain>     filled rectangle
 *   fill    <x> <y> <terrain>                 flood fill
 *   noise   <seed> <scale> <base>:<w> ... [octaves=N] [persistence=P]
 *                                             regenerate the whole base layer
 *   feature_noise <seed> <scale> <feature|none>:<w> ... [octaves=N]
 *                                             scatter features (respects allowed_on)
 *   place   <entity> <x> <y> [key=value ...]  place entity (replaces occupant)
 *   remove  <x> <y>                           remove entity at tile
 *   erase   <x> <y> <radius>                  remove entities in square
 *   move    <x0> <y0> <x1> <y1>               move entity
 *   prop    <x> <y> <key> <value>             set entity property ("" clears)
 *   spawn   <x> <y>                           set player start
 *   meta    <name|biome|description> <text...>
 *
 * Full reference with examples: docs/EDIT_COMMANDS.md
 */
#ifndef WORLD_EDIT_CMD_H
#define WORLD_EDIT_CMD_H

#include <stdbool.h>
#include <stddef.h>

#include "region.h"

/* Execute a single command line. Returns true on success (or blank/comment).
 * On failure, err receives a human/LLM-readable message. */
bool edit_cmd_exec(Region *r, const char *line, char *err, size_t errcap);

typedef struct {
    int executed;     /* commands that succeeded */
    int failed;       /* commands that failed (execution continues) */
    char first_error[256];
} EditScriptReport;

/* Execute a multi-line script. Never stops early: each failing line is
 * counted and the first error is kept (prefixed with its line number). */
void edit_cmd_exec_script(Region *r, const char *script, EditScriptReport *rep);

#endif
