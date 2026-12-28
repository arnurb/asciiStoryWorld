#include "edit_cmd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../core/util.h"
#include "ecology.h"
#include "gen_tools.h"
#include "region_edit.h"
#include "registry.h"

#define MAX_ARGS 32
#define ARG_CAP 512

typedef struct {
    int argc;
    char argv[MAX_ARGS][ARG_CAP];
    const char *rest[MAX_ARGS]; /* raw text after arg i (for free-text meta) */
} Args;

static void split_args(const char *line, Args *a)
{
    const char *cur = line;
    a->argc = 0;
    while (a->argc < MAX_ARGS) {
        a->rest[a->argc] = cur;
        if (!tok_next(&cur, a->argv[a->argc], ARG_CAP)) break;
        a->argc++;
    }
}

static bool to_int(const char *s, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (!*s || *end) return false;
    *out = (int)v;
    return true;
}

static bool ints(const Args *a, int from, int count, int *out, char *err, size_t errcap)
{
    for (int i = 0; i < count; i++)
        if (!to_int(a->argv[from + i], &out[i]))
            return set_err(err, errcap, "'%s': expected an integer, got '%s'", a->argv[0], a->argv[from + i]);
    return true;
}

static bool want(const Args *a, int n, const char *usage, char *err, size_t errcap)
{
    if (a->argc < n) return set_err(err, errcap, "usage: %s", usage);
    return true;
}

static bool terrain_arg(const char *s, int *out, char *err, size_t errcap)
{
    *out = terrain_parse(s);
    if ((*out < 0 || *out == TERRAIN_NONE) && entity_parse(s) >= 0)
        return set_err(err, errcap, "'%s' is an entity, not terrain: use  place %s <x> <y> [key=value ...]", s, s);
    if (*out < 0 || *out == TERRAIN_NONE)
        return set_err(err, errcap, "unknown terrain '%s' (use a glyph or id from the legend; use 'erase' to clear layers)", s);
    return true;
}

static bool result(EditResult r, const char *cmd, char *err, size_t errcap)
{
    if (r == EDIT_OK) return true;
    return set_err(err, errcap, "%s: %s", cmd, edit_result_str(r));
}

/* noise / cover_noise / feature_noise <seed> <scale> <terrain>:<weight> ... [octaves=N] [persistence=P] */
static bool parse_noise(const Args *a, TerrainLayer layer, NoiseParams *np, char *err, size_t errcap)
{
    const char *cmd = a->argv[0];
    const char *kind = layer == LAYER_BASE ? "base" : layer == LAYER_COVER ? "cover|none" : "feature|none";
    if (a->argc < 4)
        return set_err(err, errcap, "usage: %s <seed> <scale> <%s>:<weight> ... [octaves=N] [persistence=P]", cmd, kind);
    noise_params_default(np, layer);
    np->n_bands = 0;
    char *end;
    unsigned long seed = strtoul(a->argv[1], &end, 10);
    if (*end) return set_err(err, errcap, "%s: seed must be a non-negative integer", cmd);
    np->seed = (uint32_t)seed;
    np->scale = strtof(a->argv[2], &end);
    if (*end || np->scale <= 0) return set_err(err, errcap, "%s: scale must be a positive number", cmd);
    for (int i = 3; i < a->argc; i++) {
        char tokbuf[ARG_CAP];
        str_copy(tokbuf, sizeof tokbuf, a->argv[i]);
        char *kv = tok_split_kv(tokbuf);
        if (kv) {
            if (strcmp(tokbuf, "octaves") == 0) np->octaves = atoi(kv);
            else if (strcmp(tokbuf, "persistence") == 0) np->persistence = strtof(kv, NULL);
            else return set_err(err, errcap, "%s: unknown option '%s'", cmd, tokbuf);
            continue;
        }
        char *colon = strrchr(tokbuf, ':');
        if (!colon || colon == tokbuf) return set_err(err, errcap, "%s: band '%s' must be <terrain>:<weight>", cmd, a->argv[i]);
        *colon = '\0';
        int t = terrain_parse(tokbuf);
        bool ok = terrain_layer(t) == (int)layer || (t == TERRAIN_NONE && layer != LAYER_BASE);
        if (!ok) return set_err(err, errcap, "%s: '%s' is not a %s terrain", cmd, tokbuf, kind);
        if (np->n_bands >= NOISE_MAX_BANDS) return set_err(err, errcap, "%s: at most %d bands", cmd, NOISE_MAX_BANDS);
        np->bands[np->n_bands++] = (NoiseBand){ t, strtof(colon + 1, NULL) };
    }
    return true;
}

/* Like result(), but explains which bases a refused feature allows. */
static bool terrain_result(EditResult res, const char *cmd, int t, char *err, size_t errcap)
{
    if (res == EDIT_ERR_CONSTRAINT) {
        char on[128];
        terrain_allowed_str(t, on, sizeof on);
        return set_err(err, errcap, "%s: %s can only be placed on: %s", cmd, TERRAIN_DEFS[t].id, on);
    }
    return result(res, cmd, err, errcap);
}

/* ===================================================================== */
/* Generation tools (gen_tools.h): options are key=value or bare flags.  */

/* Value of key=value among argv[from..], or NULL. */
static const char *opt(const Args *a, int from, const char *key)
{
    size_t n = strlen(key);
    for (int i = from; i < a->argc; i++)
        if (strncmp(a->argv[i], key, n) == 0 && a->argv[i][n] == '=') return a->argv[i] + n + 1;
    return NULL;
}

static bool flag(const Args *a, int from, const char *name)
{
    for (int i = from; i < a->argc; i++)
        if (strcmp(a->argv[i], name) == 0) return true;
    return false;
}

static int opt_int(const Args *a, int from, const char *key, int def)
{
    const char *v = opt(a, from, key);
    return v ? atoi(v) : def;
}

static float opt_float(const Args *a, int from, const char *key, float def)
{
    const char *v = opt(a, from, key);
    return v ? strtof(v, NULL) : def;
}

/* Terrain option: returns def if absent, -1 for "none", -3 if unknown. */
static int opt_terrain(const Args *a, int from, const char *key, int def)
{
    const char *v = opt(a, from, key);
    if (!v) return def;
    if (strcmp(v, "none") == 0) return -1;
    int t = terrain_parse(v);
    return (t < 0 || t == TERRAIN_NONE) ? -3 : t;
}

/* Default seed: a hash of the command text, so the same command always gives
 * the same result; seed=N overrides. */
static uint32_t cmd_seed(const Args *a, int from, const char *line)
{
    const char *v = opt(a, from, "seed");
    if (v) return (uint32_t)strtoul(v, NULL, 10);
    uint32_t h = 2166136261u;
    for (const char *p = line; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    return h;
}

/* in=all|rect:x0,y0,x1,y1|disk:cx,cy,r  on=a|b  field=name>v|name<v|name:lo..hi */
static bool parse_filter(const Args *a, int from, GenFilter *f, char *err, size_t errcap)
{
    gen_filter_init(f);
    const char *in = opt(a, from, "in");
    if (in && strncmp(in, "rect:", 5) == 0) {
        if (sscanf(in + 5, "%d,%d,%d,%d", &f->x0, &f->y0, &f->x1, &f->y1) != 4)
            return set_err(err, errcap, "in=rect:x0,y0,x1,y1");
        if (f->x0 > f->x1) { int t = f->x0; f->x0 = f->x1; f->x1 = t; }
        if (f->y0 > f->y1) { int t = f->y0; f->y0 = f->y1; f->y1 = t; }
        f->shape = 1;
    } else if (in && strncmp(in, "disk:", 5) == 0) {
        if (sscanf(in + 5, "%d,%d,%d", &f->cx, &f->cy, &f->r) != 3) return set_err(err, errcap, "in=disk:cx,cy,r");
        f->shape = 2;
    } else if (in && strcmp(in, "all") != 0) {
        return set_err(err, errcap, "in= must be all, rect:x0,y0,x1,y1 or disk:cx,cy,r");
    }
    const char *on = opt(a, from, "on");
    if (on) {
        char buf[256];
        str_copy(buf, sizeof buf, on);
        char *save = NULL;
        for (char *t = str_tok(buf, "|,", &save); t && f->n_on < GEN_FILTER_MAX_ON; t = str_tok(NULL, "|,", &save)) {
            int id = terrain_parse(t);
            if (id < 0 || id == TERRAIN_NONE) return set_err(err, errcap, "on=: unknown terrain '%s'", t);
            f->on[f->n_on++] = id;
        }
    }
    const char *fv = opt(a, from, "field");
    if (fv) {
        char name[32];
        float lo, hi;
        if (sscanf(fv, "%31[^:<>]:%f..%f", name, &lo, &hi) == 3) { f->lo = lo; f->hi = hi; }
        else if (sscanf(fv, "%31[^<>]>%f", name, &lo) == 2) { f->lo = lo; f->hi = 1.0f; }
        else if (sscanf(fv, "%31[^<>]<%f", name, &hi) == 2) { f->lo = 0.0f; f->hi = hi; }
        else return set_err(err, errcap, "field= must be name>v, name<v or name:lo..hi");
        f->field = gen_field_find(name);
        if (f->field < 0) return set_err(err, errcap, "unknown field '%s' (create it with: field %s <scale>)", name, name);
    }
    return true;
}

static bool need_terrain(int t, const char *what, char *err, size_t errcap)
{
    if (t == -3) return set_err(err, errcap, "%s: unknown terrain (use an id from the legend)", what);
    return true;
}

/* Returns 1 handled ok, 0 handled with error, -1 not a generation command. */
static int gen_cmd_exec(Region *r, const Args *a, const char *line, char *err, size_t errcap)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };

    if (strcmp(cmd, "field") == 0) {
        if (!want(a, 3, "field <name> <scale> [octaves=3] [seed=N]", err, errcap)) return 0;
        if (gen_field(a->argv[1], strtof(a->argv[2], NULL), opt_int(a, 3, "octaves", 3), cmd_seed(a, 3, line)) < 0)
            return set_err(err, errcap, "field: too many fields (max %d)", GEN_MAX_FIELDS), 0;
        return 1;
    }
    if (strcmp(cmd, "bands") == 0) {
        if (!want(a, 3, "bands <field> <th>:<terrain|keep> ... [in=..] [on=..] [fade=N]", err, errcap)) return 0;
        int f = gen_field_find(a->argv[1]);
        if (f < 0) return set_err(err, errcap, "bands: unknown field '%s'", a->argv[1]), 0;
        float th[16];
        int types[16], n = 0;
        for (int i = 2; i < a->argc && n < 16; i++) {
            if (strchr(a->argv[i], '=')) continue; /* option */
            char buf[128];
            str_copy(buf, sizeof buf, a->argv[i]);
            char *c = strchr(buf, ':');
            if (!c) return set_err(err, errcap, "bands: '%s' must be <threshold>:<terrain|keep>", a->argv[i]), 0;
            *c = '\0';
            th[n] = strtof(buf, NULL);
            if (strcmp(c + 1, "keep") == 0) types[n] = GEN_KEEP;
            else {
                types[n] = terrain_parse(c + 1);
                if (types[n] < 0 || types[n] == TERRAIN_NONE)
                    return set_err(err, errcap, "bands: unknown terrain '%s'", c + 1), 0;
            }
            n++;
        }
        GenFilter flt;
        if (!parse_filter(a, 2, &flt, err, errcap)) return 0;
        flt.fade = opt_int(a, 2, "fade", 0);
        return result(gen_bands(r, f, th, types, n, &flt), cmd, err, errcap);
    }
    if (strcmp(cmd, "scatter") == 0) {
        if (!want(a, 3, "scatter <terrain|entity> <prob> [in=..] [on=..] [field=..] [spacing=N] [max=N] [seed=N]", err,
                  errcap)) return 0;
        int t = terrain_parse(a->argv[1]);
        bool ent = false;
        if (t < 0 || t == TERRAIN_NONE) {
            t = entity_parse(a->argv[1]);
            ent = true;
            if (t < 0) return set_err(err, errcap, "scatter: unknown terrain or entity '%s'", a->argv[1]), 0;
        }
        GenFilter flt;
        if (!parse_filter(a, 3, &flt, err, errcap)) return 0;
        int placed = 0;
        gen_scatter(r, t, ent, strtof(a->argv[2], NULL), &flt, opt_int(a, 3, "spacing", 0), opt_int(a, 3, "max", 0),
                    cmd_seed(a, 3, line), &placed);
        return 1;
    }
    if (strcmp(cmd, "path") == 0) {
        int pts[64], n = 0, i = 1;
        for (; i < a->argc && n < 32; i++) {
            int x, y;
            if (sscanf(a->argv[i], "%d,%d", &x, &y) != 2 || strchr(a->argv[i], '=')) break;
            pts[2 * n] = x;
            pts[2 * n + 1] = y;
            n++;
        }
        if (n < 2)
            return set_err(err, errcap, "usage: path <x,y> <x,y> ... [type=dirt|water|none] [width=1] [wobble=0] [clear] [wear] "
                                        "[bank=sand] [bank_width=1] [route] [seed=N]"), 0;
        int type = opt_terrain(a, i, "type", -1), bank = opt_terrain(a, i, "bank", -1);
        if (!need_terrain(type, "path type", err, errcap) || !need_terrain(bank, "path bank", err, errcap)) return 0;
        return result(gen_path_ex(r, pts, n, type, opt_int(a, i, "width", 1), opt_int(a, i, "wobble", 0), flag(a, i, "clear"),
                                  flag(a, i, "wear"), bank, opt_int(a, i, "bank_width", 1), flag(a, i, "route"), cmd_seed(a, i, line)),
                      cmd, err, errcap);
    }
    if (strcmp(cmd, "outline") == 0) {
        int t;
        if (a->argc >= 6 && ints(a, 1, 4, v, NULL, 0)) { /* rectangle form */
            if (!terrain_arg(a->argv[5], &t, err, errcap)) return 0;
            return result(gen_frame(r, v[0], v[1], v[2], v[3], t), cmd, err, errcap);
        }
        if (!want(a, 4, "outline <x> <y> <terrain> [inner|outer]   or   outline <x0> <y0> <x1> <y1> <terrain>", err, errcap) ||
            !ints(a, 1, 2, v, err, errcap)) return 0;
        if (!terrain_arg(a->argv[3], &t, err, errcap)) return 0;
        int mode = flag(a, 4, "inner") ? 0 : flag(a, 4, "outer") ? 1 : 2;
        return result(gen_outline(r, v[0], v[1], t, mode), cmd, err, errcap);
    }
    if (strcmp(cmd, "exits") == 0) {
        if (!want(a, 2, "exits <sides e.g. nsw> [type=dirt] [width=2] [wobble=2] [from=x,y] [seed=N]", err, errcap)) return 0;
        int fx = REGION_W / 2, fy = REGION_H / 2;
        const char *from = opt(a, 2, "from");
        if (from && sscanf(from, "%d,%d", &fx, &fy) != 2) return set_err(err, errcap, "exits: from=x,y"), 0;
        int type = opt_terrain(a, 2, "type", TER_DIRT);
        if (!need_terrain(type, "exits type", err, errcap)) return 0;
        return result(gen_exits(r, a->argv[1], fx, fy, type, opt_int(a, 2, "width", 2), opt_int(a, 2, "wobble", 2),
                                cmd_seed(a, 2, line)), cmd, err, errcap);
    }
    if (strcmp(cmd, "blob") == 0 || strcmp(cmd, "ring") == 0) {
        bool blob = cmd[0] == 'b';
        if (!want(a, 5, blob ? "blob <cx> <cy> <r> <terrain> [jitter=0.3] [seed=N]" : "ring <cx> <cy> <r> <terrain> [gaps=0] [seed=N]",
                  err, errcap) || !ints(a, 1, 3, v, err, errcap)) return 0;
        int t;
        if (!terrain_arg(a->argv[4], &t, err, errcap)) return 0;
        EditResult res = blob ? gen_blob(r, v[0], v[1], v[2], t, opt_float(a, 5, "jitter", 0.3f), cmd_seed(a, 5, line))
                              : gen_ring(r, v[0], v[1], v[2], t, opt_int(a, 5, "gaps", 0), cmd_seed(a, 5, line));
        return result(res, cmd, err, errcap);
    }
    if (strcmp(cmd, "building") == 0) {
        const char *usage = "building <x0> <y0> <x1> <y1> [shape=rect|L|T|U|cross|round]  or  building rect:x0,y0,x1,y1 "
                            "[rect:..] [circle:cx,cy,r] ...  then [walls=wood_wall] [floor=floor] [door=auto|n|s|e|w|none] "
                            "[locked] [windows=0] [window=stained_window] [nojoin] [seed=N]";
        GenShape sh[GEN_MAX_SHAPES];
        int ns = 0, opt_from = 1;
        if (a->argc >= 5 && to_int(a->argv[1], &v[0]) && to_int(a->argv[2], &v[1]) && to_int(a->argv[3], &v[2]) &&
            to_int(a->argv[4], &v[3])) {
            const char *shp = opt(a, 5, "shape");
            gen_shape_preset(sh, &ns, v[0], v[1], v[2], v[3], shp ? shp : "rect", cmd_seed(a, 5, line));
            opt_from = 5;
        } else {
            for (int i = 1; i < a->argc && ns < GEN_MAX_SHAPES; i++) {
                GenShape g = { 0 };
                if (sscanf(a->argv[i], "rect:%d,%d,%d,%d", &g.x0, &g.y0, &g.x1, &g.y1) == 4) g.kind = 0;
                else if (sscanf(a->argv[i], "circle:%d,%d,%d", &g.cx, &g.cy, &g.r) == 3) g.kind = 1;
                else continue;
                sh[ns++] = g;
                opt_from = i + 1;
            }
            if (!ns) return set_err(err, errcap, "usage: %s", usage), 0;
        }
        int wall = opt_terrain(a, opt_from, "walls", TER_WOOD_WALL), floor = opt_terrain(a, opt_from, "floor", TER_FLOOR);
        if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
        DoorSide d = gen_door_side_parse(opt(a, opt_from, "door"));
        if ((int)d < 0) return set_err(err, errcap, "door= must be auto, n, s, e, w or none"), 0;
        int win = opt_terrain(a, opt_from, "window", -1);
        if (!need_terrain(win, "window", err, errcap)) return 0;
        EditResult res = gen_building_ex(r, sh, ns, wall, floor, d, flag(a, opt_from, "locked"), opt_int(a, opt_from, "windows", 0),
                                         win, !flag(a, opt_from, "nojoin"), cmd_seed(a, opt_from, line), NULL, NULL);
        if (res == EDIT_ERR_CONSTRAINT && gen_last_error[0]) return set_err(err, errcap, "building: %s", gen_last_error), 0;
        return result(res, cmd, err, errcap);
    }
    if (strcmp(cmd, "partition") == 0) {
        if (!want(a, 5, "partition <x0> <y0> <x1> <y1> [walls=wood_wall] [doors=1] [seed=N]", err, errcap) ||
            !ints(a, 1, 4, v, err, errcap)) return 0;
        int wall = opt_terrain(a, 5, "walls", TER_WOOD_WALL);
        if (!need_terrain(wall, "walls", err, errcap)) return 0;
        return result(gen_partition(r, v[0], v[1], v[2], v[3], wall, opt_int(a, 5, "doors", 1), cmd_seed(a, 5, line)), cmd, err, errcap);
    }
    if (strcmp(cmd, "dress") == 0) {
        if (!want(a, 6, "dress <x0> <y0> <x1> <y1> <entity>[:count][@wall|@center|@corner|@near|@near:<entity>|@rows|@any] ... [seed=N]",
                  err, errcap) || !ints(a, 1, 4, v, err, errcap)) return 0;
        DressItem items[16];
        int n = 0;
        for (int i = 5; i < a->argc && n < 16; i++) {
            if (strchr(a->argv[i], '=')) continue;
            char buf[128];
            str_copy(buf, sizeof buf, a->argv[i]);
            char *at = strchr(buf, '@'), *near = NULL;
            if (at) { *at++ = '\0'; near = strchr(at, ':'); if (near) *near++ = '\0'; }
            char *colon = strchr(buf, ':');
            int count = 1;
            if (colon) { *colon = '\0'; count = atoi(colon + 1); }
            int t = entity_parse(buf);
            if (t < 0) return set_err(err, errcap, "dress: unknown entity '%s'", buf), 0;
            DressWhere w = gen_dress_where_parse(at);
            if ((int)w < 0) return set_err(err, errcap, "dress: placement must be @wall, @center, @corner, @near[:entity], @rows or @any"), 0;
            int nt = -1;
            if (near && (nt = entity_parse(near)) < 0) return set_err(err, errcap, "dress: unknown entity '%s'", near), 0;
            items[n++] = (DressItem){ t, count, w, nt };
        }
        if (!n) return set_err(err, errcap, "dress: list at least one item"), 0;
        gen_dress(r, v[0], v[1], v[2], v[3], items, n, cmd_seed(a, 5, line), NULL);
        if (gen_last_error[0]) return set_err(err, errcap, "dress: %s", gen_last_error), 0; /* partial: kept, but reported */
        return 1;
    }
    if (strcmp(cmd, "mirror") == 0) {
        if (!want(a, 5, "mirror <x0> <y0> <x1> <y1> [axis=x|y|both]", err, errcap) || !ints(a, 1, 4, v, err, errcap)) return 0;
        const char *ax = opt(a, 5, "axis");
        char c = !ax || strcmp(ax, "x") == 0 ? 'x' : strcmp(ax, "y") == 0 ? 'y' : strcmp(ax, "both") == 0 ? 'b' : 0;
        if (!c) return set_err(err, errcap, "mirror: axis= must be x, y or both"), 0;
        return result(gen_mirror(r, v[0], v[1], v[2], v[3], c), cmd, err, errcap);
    }
    if (strcmp(cmd, "run") == 0) {
        if (!want(a, 2, "run <script file>", err, errcap)) return 0;
        char *text = file_read_all(a->argv[1], NULL);
        if (!text) return set_err(err, errcap, "run: cannot read %s", a->argv[1]), 0;
        EditScriptReport rep;
        edit_cmd_exec_script(r, text, &rep);
        free(text);
        if (rep.failed) return set_err(err, errcap, "run: %d ok, %d failed; %s", rep.executed, rep.failed, rep.first_error), 0;
        return 1;
    }
    if (strcmp(cmd, "connect") == 0) {
        gen_connect(r, opt_int(a, 1, "min", 4));
        return 1;
    }
    if (strcmp(cmd, "ruin") == 0) {
        if (!want(a, 5, "ruin <x0> <y0> <x1> <y1> [walls=stone_wall] [floor=none] [decay=0.4] [seed=N]", err, errcap) ||
            !ints(a, 1, 4, v, err, errcap)) return 0;
        int wall = opt_terrain(a, 5, "walls", TER_STONE_WALL), floor = opt_terrain(a, 5, "floor", -1);
        if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
        return result(gen_ruin(r, v[0], v[1], v[2], v[3], wall, floor, opt_float(a, 5, "decay", 0.4f), cmd_seed(a, 5, line)),
                      cmd, err, errcap);
    }
    if (strcmp(cmd, "maze") == 0) {
        if (!want(a, 5, "maze <x0> <y0> <x1> <y1> [cell=3] [walls=stone_wall] [floor=none] [braid=0.05] [entrance=auto|n|s|e|w] [seed=N]",
                  err, errcap) || !ints(a, 1, 4, v, err, errcap)) return 0;
        int wall = opt_terrain(a, 5, "walls", TER_STONE_WALL), floor = opt_terrain(a, 5, "floor", -1);
        if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
        DoorSide e = gen_door_side_parse(opt(a, 5, "entrance"));
        if ((int)e < 0 || e == DOOR_NONE) return set_err(err, errcap, "entrance= must be auto, n, s, e or w"), 0;
        return result(gen_maze(r, v[0], v[1], v[2], v[3], opt_int(a, 5, "cell", 3), wall, floor, opt_float(a, 5, "braid", 0.05f),
                               e, cmd_seed(a, 5, line), NULL, NULL, NULL, NULL), cmd, err, errcap);
    }
    if (strcmp(cmd, "cave") == 0) {
        if (!want(a, 5, "cave <x0> <y0> <x1> <y1> [walls=rock_wall] [floor=stone] [fill=0.45] [steps=4] [seed=N]", err, errcap) ||
            !ints(a, 1, 4, v, err, errcap)) return 0;
        int wall = opt_terrain(a, 5, "walls", TER_ROCK_WALL), floor = opt_terrain(a, 5, "floor", TER_STONE);
        if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
        return result(gen_cave(r, v[0], v[1], v[2], v[3], wall, floor, opt_float(a, 5, "fill", 0.45f), opt_int(a, 5, "steps", 4),
                               cmd_seed(a, 5, line)), cmd, err, errcap);
    }
    return -1;
}

bool edit_cmd_exec(Region *r, const char *line, char *err, size_t errcap)
{
    Args a;
    split_args(line, &a);
    if (a.argc == 0 || a.argv[0][0] == '#') return true;
    const char *cmd = a.argv[0];
    int v[6] = { 0 }, t = -1;
    int gen = gen_cmd_exec(r, &a, line, err, errcap);
    if (gen >= 0) return gen == 1;

    if (strcmp(cmd, "terrain") == 0) {
        if (!want(&a, 4, "terrain <x> <y> <terrain>", err, errcap) || !ints(&a, 1, 2, v, err, errcap) ||
            !terrain_arg(a.argv[3], &t, err, errcap)) return false;
        return terrain_result(edit_set_terrain(r, v[0], v[1], t), cmd, t, err, errcap);
    }
    if (strcmp(cmd, "brush") == 0) {
        if (!want(&a, 5, "brush <x> <y> <radius> <terrain>", err, errcap) || !ints(&a, 1, 3, v, err, errcap) ||
            !terrain_arg(a.argv[4], &t, err, errcap)) return false;
        return terrain_result(edit_brush(r, v[0], v[1], v[2], t), cmd, t, err, errcap);
    }
    if (strcmp(cmd, "line") == 0) {
        if (!want(&a, 7, "line <x0> <y0> <x1> <y1> <radius> <terrain>", err, errcap) ||
            !ints(&a, 1, 5, v, err, errcap) || !terrain_arg(a.argv[6], &t, err, errcap)) return false;
        return terrain_result(edit_brush_line(r, v[0], v[1], v[2], v[3], v[4], t), cmd, t, err, errcap);
    }
    if (strcmp(cmd, "rect") == 0) {
        if (!want(&a, 6, "rect <x0> <y0> <x1> <y1> <terrain>", err, errcap) || !ints(&a, 1, 4, v, err, errcap) ||
            !terrain_arg(a.argv[5], &t, err, errcap)) return false;
        return terrain_result(edit_fill_rect(r, v[0], v[1], v[2], v[3], t), cmd, t, err, errcap);
    }
    if (strcmp(cmd, "fill") == 0) {
        if (!want(&a, 4, "fill <x> <y> <terrain>", err, errcap) || !ints(&a, 1, 2, v, err, errcap) ||
            !terrain_arg(a.argv[3], &t, err, errcap)) return false;
        return terrain_result(edit_flood_fill(r, v[0], v[1], t), cmd, t, err, errcap);
    }
    if (strcmp(cmd, "noise") == 0 || strcmp(cmd, "cover_noise") == 0 || strcmp(cmd, "feature_noise") == 0) {
        TerrainLayer layer = cmd[0] == 'n' ? LAYER_BASE : cmd[0] == 'c' ? LAYER_COVER : LAYER_FEATURE;
        NoiseParams np;
        if (!parse_noise(&a, layer, &np, err, errcap)) return false;
        return result(edit_noise(r, layer, &np), cmd, err, errcap);
    }
    if (strcmp(cmd, "populate") == 0) {
        if (!want(&a, 2, "populate <seed> [density=F] [only=deer,wolf,...] [keep]", err, errcap)) return false;
        PopulateParams pp;
        populate_params_default(&pp);
        char *end;
        pp.seed = (uint32_t)strtoul(a.argv[1], &end, 10);
        if (*end) return set_err(err, errcap, "populate: seed must be a non-negative integer");
        for (int i = 2; i < a.argc; i++) {
            char kv[ARG_CAP];
            str_copy(kv, sizeof kv, a.argv[i]);
            if (strcmp(kv, "keep") == 0) { pp.keep = true; continue; }
            char *val = tok_split_kv(kv);
            if (val && strcmp(kv, "density") == 0) { pp.density = strtof(val, NULL); continue; }
            if (val && strcmp(kv, "only") == 0) {
                pp.enabled = 0;
                char *save = NULL;
                for (char *n = str_tok(val, ",", &save); n; n = str_tok(NULL, ",", &save)) {
                    int ri = ecology_rule_for(entity_from_id(n));
                    if (ri < 0) return set_err(err, errcap, "populate: '%s' has no spawn rule", n);
                    pp.enabled |= 1u << ri;
                }
                continue;
            }
            return set_err(err, errcap, "populate: unknown option '%s'", a.argv[i]);
        }
        return result(edit_populate(r, &pp, NULL), cmd, err, errcap);
    }
    if (strcmp(cmd, "place") == 0) {
        if (!want(&a, 4, "place <entity> <x> <y> [key=value ...]", err, errcap) || !ints(&a, 2, 2, v, err, errcap))
            return false;
        t = entity_parse(a.argv[1]);
        if (t < 0) return set_err(err, errcap, "unknown entity '%s' (use a glyph or type id from the legend)", a.argv[1]);
        char props[ENTITY_PROPS_CAP] = "";
        for (int i = 4; i < a.argc; i++) {
            char kv[ARG_CAP];
            str_copy(kv, sizeof kv, a.argv[i]);
            char *val = tok_split_kv(kv);
            if (!val) return set_err(err, errcap, "place: property '%s' must be key=value", a.argv[i]);
            if (strcmp(kv, "type") == 0) { /* allow `place N x y type=merchant` */
                int tt = entity_from_id(val);
                if (tt < 0) return set_err(err, errcap, "unknown entity type '%s'", val);
                t = tt;
                continue;
            }
            if (!prop_set(props, sizeof props, kv, val)) return set_err(err, errcap, "place: properties too long");
        }
        return result(edit_place_entity(r, t, v[0], v[1], props), cmd, err, errcap);
    }
    if (strcmp(cmd, "remove") == 0) {
        if (!want(&a, 3, "remove <x> <y>", err, errcap) || !ints(&a, 1, 2, v, err, errcap)) return false;
        return result(edit_remove_entity_at(r, v[0], v[1]), cmd, err, errcap);
    }
    if (strcmp(cmd, "erase") == 0) {
        if (!want(&a, 4, "erase <x> <y> <radius> [cover,feature,entity|all]", err, errcap) || !ints(&a, 1, 3, v, err, errcap))
            return false;
        unsigned layers = a.argc > 4 ? edit_erase_parse(a.argv[4]) : ERASE_ALL;
        if (!layers) return set_err(err, errcap, "erase: layers must be a comma list of cover, feature, entity (or all)");
        return result(edit_erase(r, v[0], v[1], v[2], layers), cmd, err, errcap);
    }
    if (strcmp(cmd, "replace") == 0) {
        if (!want(&a, 7, "replace <x0> <y0> <x1> <y1> <from|any|none> <to|none>", err, errcap) || !ints(&a, 1, 4, v, err, errcap))
            return false;
        int from = strcmp(a.argv[5], "any") == 0 ? TERRAIN_ANY : terrain_parse(a.argv[5]);
        int to = terrain_parse(a.argv[6]);
        if (from == -1 && strcmp(a.argv[5], "any") != 0) return set_err(err, errcap, "replace: unknown terrain '%s'", a.argv[5]);
        if (to < 0) return set_err(err, errcap, "replace: unknown terrain '%s'", a.argv[6]);
        EditResult res = edit_replace_rect(r, v[0], v[1], v[2], v[3], from, to);
        if (res == EDIT_ERR_BAD_ARG)
            return set_err(err, errcap, "replace: 'from' and 'to' must be on the same layer (base/cover/feature); "
                                        "the base can't be none; use clear to empty a layer");
        return to != TERRAIN_NONE ? terrain_result(res, cmd, to, err, errcap) : result(res, cmd, err, errcap);
    }
    if (strcmp(cmd, "clear") == 0) {
        if (!want(&a, 5, "clear <x0> <y0> <x1> <y1> [cover,feature,entity|all]", err, errcap) || !ints(&a, 1, 4, v, err, errcap))
            return false;
        unsigned layers = a.argc > 5 ? edit_erase_parse(a.argv[5]) : ERASE_ALL;
        if (!layers) return set_err(err, errcap, "clear: layers must be a comma list of cover, feature, entity (or all)");
        return result(edit_erase_rect(r, v[0], v[1], v[2], v[3], layers), cmd, err, errcap);
    }
    if (strcmp(cmd, "move") == 0) {
        if (!want(&a, 5, "move <x0> <y0> <x1> <y1>", err, errcap) || !ints(&a, 1, 4, v, err, errcap)) return false;
        return result(edit_move_entity(r, v[0], v[1], v[2], v[3]), cmd, err, errcap);
    }
    if (strcmp(cmd, "prop") == 0) {
        if (!want(&a, 4, "prop <x> <y> <key> <value>", err, errcap) || !ints(&a, 1, 2, v, err, errcap)) return false;
        return result(edit_set_entity_prop(r, v[0], v[1], a.argv[3], a.argc > 4 ? a.argv[4] : ""), cmd, err, errcap);
    }
    if (strcmp(cmd, "spawn") == 0) {
        if (!want(&a, 3, "spawn <x> <y>", err, errcap) || !ints(&a, 1, 2, v, err, errcap)) return false;
        return result(edit_set_spawn(r, v[0], v[1]), cmd, err, errcap);
    }
    if (strcmp(cmd, "meta") == 0) {
        if (!want(&a, 3, "meta <name|biome|description> <text...>", err, errcap)) return false;
        /* take the raw remainder so unquoted multi-word text works */
        char text[ARG_CAP];
        str_copy(text, sizeof text, a.rest[2]);
        char *s = str_trim(text);
        size_t n = strlen(s);
        if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { s[n - 1] = '\0'; s++; }
        return result(edit_set_meta(r, a.argv[1], s), cmd, err, errcap);
    }
    return set_err(err, errcap, "unknown command '%s'", cmd);
}

/* ===================================================================== */
/* Script language: variables, loops, expressions.                       */
/*   set <name> <expr>                                                   */
/*   for <var> <from> <to> [step]   ...   end      (inclusive, nestable)  */
/*   ${expr} anywhere in a line is replaced by its value                  */
/*   expr: numbers, variables, + - * / % ( ), comparisons < > <= >= == != */
/*         rand(lo,hi) (integer, deterministic per script)                */

#define SCRIPT_MAX_LINES 4096
#define SCRIPT_MAX_VARS 64
typedef struct {
    char name[SCRIPT_MAX_VARS][24];
    double val[SCRIPT_MAX_VARS];
    int n;
    uint32_t rng;
    const char *err;
} ScriptEnv;

static double *var_ref(ScriptEnv *env, const char *name, bool create)
{
    for (int i = 0; i < env->n; i++)
        if (strcmp(env->name[i], name) == 0) return &env->val[i];
    if (!create || env->n >= SCRIPT_MAX_VARS) return NULL;
    str_copy(env->name[env->n], sizeof env->name[0], name);
    env->val[env->n] = 0;
    return &env->val[env->n++];
}

static double expr_cmp(ScriptEnv *env, const char **p);

static void skip_ws(const char **p) { while (**p == ' ' || **p == '\t') (*p)++; }

static double expr_atom(ScriptEnv *env, const char **p)
{
    skip_ws(p);
    if (**p == '(') {
        (*p)++;
        double v = expr_cmp(env, p);
        skip_ws(p);
        if (**p == ')') (*p)++; else env->err = "missing ')'";
        return v;
    }
    if (**p == '-') { (*p)++; return -expr_atom(env, p); }
    if ((**p >= '0' && **p <= '9') || **p == '.') {
        char *end;
        double v = strtod(*p, &end);
        *p = end;
        return v;
    }
    if ((**p >= 'a' && **p <= 'z') || (**p >= 'A' && **p <= 'Z') || **p == '_') {
        char name[24];
        int n = 0;
        while (((**p >= 'a' && **p <= 'z') || (**p >= 'A' && **p <= 'Z') || (**p >= '0' && **p <= '9') || **p == '_') && n < 23)
            name[n++] = *(*p)++;
        name[n] = '\0';
        skip_ws(p);
        if (strcmp(name, "rand") == 0 && **p == '(') {
            (*p)++;
            double lo = expr_cmp(env, p);
            skip_ws(p);
            if (**p == ',') (*p)++;
            double hi = expr_cmp(env, p);
            skip_ws(p);
            if (**p == ')') (*p)++;
            uint32_t x = env->rng ? env->rng : 0x12345u;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            env->rng = x;
            int ilo = (int)lo, ihi = (int)hi;
            return ihi <= ilo ? ilo : ilo + (int)(x % (uint32_t)(ihi - ilo + 1));
        }
        double *v = var_ref(env, name, false);
        if (!v) { env->err = "unknown variable"; return 0; }
        return *v;
    }
    env->err = "bad expression";
    return 0;
}

static double expr_mul(ScriptEnv *env, const char **p)
{
    double v = expr_atom(env, p);
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '*' && op != '/' && op != '%') return v;
        (*p)++;
        double w = expr_atom(env, p);
        if (op == '*') v *= w;
        else if (w == 0) { env->err = "division by zero"; return 0; }
        else if (op == '/') v /= w;
        else v = (double)((long)v % (long)w);
    }
}

static double expr_add(ScriptEnv *env, const char **p)
{
    double v = expr_mul(env, p);
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '+' && op != '-') return v;
        (*p)++;
        double w = expr_mul(env, p);
        v = op == '+' ? v + w : v - w;
    }
}

static double expr_cmp(ScriptEnv *env, const char **p)
{
    double v = expr_add(env, p);
    skip_ws(p);
    const char *q = *p;
    int op = 0;
    if (q[0] == '<' && q[1] == '=') op = 1; else if (q[0] == '>' && q[1] == '=') op = 2;
    else if (q[0] == '=' && q[1] == '=') op = 3; else if (q[0] == '!' && q[1] == '=') op = 4;
    else if (q[0] == '<') op = 5; else if (q[0] == '>') op = 6;
    if (!op) return v;
    *p += op <= 4 ? 2 : 1;
    double w = expr_add(env, p);
    switch (op) {
    case 1: return v <= w; case 2: return v >= w; case 3: return v == w; case 4: return v != w;
    case 5: return v < w; default: return v > w;
    }
}

static double eval(ScriptEnv *env, const char *text)
{
    const char *p = text;
    env->err = NULL;
    double v = expr_cmp(env, &p);
    skip_ws(&p);
    if (*p && !env->err) env->err = "unexpected text in expression";
    return v;
}

static void fmt_num(char *out, size_t cap, double v)
{
    if (v == (double)(long)v) snprintf(out, cap, "%ld", (long)v);
    else snprintf(out, cap, "%.3g", v);
}

/* Replace every ${expr} in line. Returns false (env->err set) on a bad expression. */
static bool substitute(ScriptEnv *env, const char *in, char *out, size_t cap)
{
    size_t n = 0;
    while (*in && n + 1 < cap) {
        if (in[0] == '$' && in[1] == '{') {
            const char *close = strchr(in + 2, '}');
            if (!close) { env->err = "missing '}'"; return false; }
            char expr[256], num[32];
            size_t len = (size_t)(close - (in + 2));
            if (len >= sizeof expr) len = sizeof expr - 1;
            memcpy(expr, in + 2, len);
            expr[len] = '\0';
            double v = eval(env, expr);
            if (env->err) return false;
            fmt_num(num, sizeof num, v);
            for (const char *c = num; *c && n + 1 < cap; c++) out[n++] = *c;
            in = close + 1;
            continue;
        }
        out[n++] = *in++;
    }
    out[n] = '\0';
    return true;
}

static int g_script_depth = 0;

void edit_cmd_exec_script(Region *r, const char *script, EditScriptReport *rep)
{
    memset(rep, 0, sizeof *rep);
    if (g_script_depth > 4) { snprintf(rep->first_error, sizeof rep->first_error, "scripts nested too deeply"); rep->failed++; return; }
    g_script_depth++;
    /* split into lines */
    size_t len = strlen(script);
    char *buf = malloc(len + 1);
    if (!buf) { g_script_depth--; return; }
    memcpy(buf, script, len + 1);
    char **lines = malloc(sizeof(char *) * SCRIPT_MAX_LINES);
    int nl = 0;
    for (char *p = buf; p && nl < SCRIPT_MAX_LINES;) {
        lines[nl++] = p;
        char *e = strchr(p, '\n');
        if (!e) break;
        *e = '\0';
        p = e + 1;
    }
    ScriptEnv *env = calloc(1, sizeof *env);
    uint32_t h = 2166136261u;
    for (const char *c = script; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
    env->rng = h | 1u;
    struct { int var; double to, step; int start; } loops[16];
    int nloops = 0;
    char line[2048], err[256];
#define FAIL(msg) do { rep->failed++; if (!rep->first_error[0]) snprintf(rep->first_error, sizeof rep->first_error, "line %d: %.200s", pc + 1, msg); } while (0)
    for (int pc = 0; pc < nl; pc++) {
        char raw[2048];
        str_copy(raw, sizeof raw, lines[pc]);
        char *s = str_trim(raw);
        if (!*s || s[0] == '#' || is_md_fence(s)) continue;
        if (strncmp(s, "end", 3) == 0 && (s[3] == '\0' || s[3] == ' ')) {
            if (!nloops) { FAIL("'end' without 'for'"); continue; }
            double *v = &env->val[loops[nloops - 1].var];
            *v += loops[nloops - 1].step;
            bool again = loops[nloops - 1].step > 0 ? *v <= loops[nloops - 1].to : *v >= loops[nloops - 1].to;
            if (again) pc = loops[nloops - 1].start;
            else nloops--;
            continue;
        }
        if (!substitute(env, s, line, sizeof line)) { FAIL(env->err); continue; }
        if (strncmp(line, "for ", 4) == 0) {
            char name[24], a1[256], a2[256], a3[256] = "1";
            int k = sscanf(line + 4, "%23s %255s %255s %255s", name, a1, a2, a3);
            if (k < 3) { FAIL("usage: for <var> <from> <to> [step]"); continue; }
            double from = eval(env, a1), to = eval(env, a2), step = eval(env, a3);
            if (env->err || step == 0 || nloops >= 16) { FAIL(env->err ? env->err : "bad loop"); continue; }
            double *v = var_ref(env, name, true);
            if (!v) { FAIL("too many variables"); continue; }
            *v = from;
            bool run = step > 0 ? from <= to : from >= to;
            if (!run) { /* skip to the matching end */
                int depth = 1;
                while (depth && ++pc < nl) {
                    char t[64];
                    str_copy(t, sizeof t, lines[pc]);
                    char *ts = str_trim(t);
                    if (strncmp(ts, "for ", 4) == 0) depth++;
                    else if (strncmp(ts, "end", 3) == 0 && (ts[3] == '\0' || ts[3] == ' ')) depth--;
                }
                continue;
            }
            loops[nloops].var = (int)(v - env->val);
            loops[nloops].to = to;
            loops[nloops].step = step;
            loops[nloops].start = pc;
            nloops++;
            continue;
        }
        if (strncmp(line, "set ", 4) == 0) {
            char name[24];
            const char *rest = line + 4;
            while (*rest == ' ') rest++;
            int n = 0;
            while (*rest && *rest != ' ' && n < 23) name[n++] = *rest++;
            name[n] = '\0';
            double v = eval(env, rest);
            if (env->err) { FAIL(env->err); continue; }
            double *ref = var_ref(env, name, true);
            if (!ref) { FAIL("too many variables"); continue; }
            *ref = v;
            continue;
        }
        if (edit_cmd_exec(r, line, err, sizeof err)) rep->executed++;
        else FAIL(err);
    }
    if (nloops) { int pc = nl - 1; FAIL("'for' without 'end'"); }
#undef FAIL
    free(env);
    free(lines);
    free(buf);
    g_script_depth--;
}
