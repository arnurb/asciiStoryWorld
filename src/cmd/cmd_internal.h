/*
 * cmd_internal.h — shared by the command implementations in src/cmd/.
 *
 * Adding a command: write `static bool cmd_name(CMD_PARAMS)` in edit_cmds.c
 * (primitive edits) or gen_cmds.c (generation tools) and add a row to that
 * file's table. Return true on success; on failure fill err (set_err) and
 * return false. Document it in docs/EDIT_COMMANDS.md.
 */
#ifndef CMD_INTERNAL_H
#define CMD_INTERNAL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../core/util.h"
#include "../gen/gen.h"
#include "../world/ecology.h"
#include "../world/region_edit.h"
#include "../world/registry.h"
#include "edit_cmd.h"

#define MAX_ARGS 32
#define ARG_CAP 512

typedef struct {
    int argc;
    char argv[MAX_ARGS][ARG_CAP];
    const char *rest[MAX_ARGS]; /* raw text after arg i (for free-text meta) */
} Args;

#define CMD_PARAMS Region *r, const Args *a, const char *line, char *err, size_t errcap
typedef struct {
    const char *name;
    bool (*run)(CMD_PARAMS);
    const char *usage;
} CmdDef;

extern const CmdDef CMD_EDIT[]; /* edit_cmds.c */
extern const CmdDef CMD_GEN[];  /* gen_cmds.c */

/* args.c */
void split_args(const char *line, Args *a);
bool to_int(const char *s, int *out);
bool ints(const Args *a, int from, int count, int *out, char *err, size_t errcap);
bool want(const Args *a, int n, const char *usage, char *err, size_t errcap);
bool terrain_arg(const char *s, int *out, char *err, size_t errcap);
bool result(EditResult r, const char *cmd, char *err, size_t errcap);
bool parse_noise(const Args *a, TerrainLayer layer, NoiseParams *np, char *err, size_t errcap);
bool terrain_result(EditResult res, const char *cmd, int t, char *err, size_t errcap);
const char *opt(const Args *a, int from, const char *key);
bool flag(const Args *a, int from, const char *name);
int opt_int(const Args *a, int from, const char *key, int def);
float opt_float(const Args *a, int from, const char *key, float def);
int opt_terrain(const Args *a, int from, const char *key, int def);
uint32_t cmd_seed(const Args *a, int from, const char *line);
bool parse_filter(const Args *a, int from, GenFilter *f, char *err, size_t errcap);
bool need_terrain(int t, const char *what, char *err, size_t errcap);

#endif
