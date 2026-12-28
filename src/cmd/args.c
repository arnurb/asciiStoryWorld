/* args.c — argument and option parsing shared by all commands. */
#include "cmd_internal.h"


void split_args(const char *line, Args *a)
{
    const char *cur = line;
    a->argc = 0;
    while (a->argc < MAX_ARGS) {
        a->rest[a->argc] = cur;
        if (!tok_next(&cur, a->argv[a->argc], ARG_CAP)) break;
        a->argc++;
    }
}

bool to_int(const char *s, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (!*s || *end) return false;
    *out = (int)v;
    return true;
}

bool ints(const Args *a, int from, int count, int *out, char *err, size_t errcap)
{
    for (int i = 0; i < count; i++)
        if (!to_int(a->argv[from + i], &out[i]))
            return set_err(err, errcap, "'%s': expected an integer, got '%s'", a->argv[0], a->argv[from + i]);
    return true;
}

bool want(const Args *a, int n, const char *usage, char *err, size_t errcap)
{
    if (a->argc < n) return set_err(err, errcap, "usage: %s", usage);
    return true;
}

bool terrain_arg(const char *s, int *out, char *err, size_t errcap)
{
    *out = terrain_parse(s);
    if ((*out < 0 || *out == TERRAIN_NONE) && entity_parse(s) >= 0)
        return set_err(err, errcap, "'%s' is an entity, not terrain: use  place %s <x> <y> [key=value ...]", s, s);
    if (*out < 0 || *out == TERRAIN_NONE)
        return set_err(err, errcap, "unknown terrain '%s' (use a glyph or id from the legend; use 'erase' to clear layers)", s);
    return true;
}

bool result(EditResult r, const char *cmd, char *err, size_t errcap)
{
    if (r == EDIT_OK) return true;
    return set_err(err, errcap, "%s: %s", cmd, edit_result_str(r));
}

/* noise / cover_noise / feature_noise <seed> <scale> <terrain>:<weight> ... [octaves=N] [persistence=P] */
bool parse_noise(const Args *a, TerrainLayer layer, NoiseParams *np, char *err, size_t errcap)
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
bool terrain_result(EditResult res, const char *cmd, int t, char *err, size_t errcap)
{
    if (res == EDIT_ERR_CONSTRAINT) {
        char on[128];
        terrain_allowed_str(t, on, sizeof on);
        return set_err(err, errcap, "%s: %s can only be placed on: %s", cmd, TERRAIN_DEFS[t].id, on);
    }
    return result(res, cmd, err, errcap);
}

/* ---- options: key=value or bare flags ------------------------------------ */

/* Value of key=value among argv[from..], or NULL. */
const char *opt(const Args *a, int from, const char *key)
{
    size_t n = strlen(key);
    for (int i = from; i < a->argc; i++)
        if (strncmp(a->argv[i], key, n) == 0 && a->argv[i][n] == '=') return a->argv[i] + n + 1;
    return NULL;
}

bool flag(const Args *a, int from, const char *name)
{
    for (int i = from; i < a->argc; i++)
        if (strcmp(a->argv[i], name) == 0) return true;
    return false;
}

int opt_int(const Args *a, int from, const char *key, int def)
{
    const char *v = opt(a, from, key);
    return v ? atoi(v) : def;
}

float opt_float(const Args *a, int from, const char *key, float def)
{
    const char *v = opt(a, from, key);
    return v ? strtof(v, NULL) : def;
}

/* Terrain option: returns def if absent, -1 for "none", -3 if unknown. */
int opt_terrain(const Args *a, int from, const char *key, int def)
{
    const char *v = opt(a, from, key);
    if (!v) return def;
    if (strcmp(v, "none") == 0) return -1;
    int t = terrain_parse(v);
    return (t < 0 || t == TERRAIN_NONE) ? -3 : t;
}

/* Default seed: a hash of the command text, so the same command always gives
 * the same result; seed=N overrides. */
uint32_t cmd_seed(const Args *a, int from, const char *line)
{
    const char *v = opt(a, from, "seed");
    if (v) return (uint32_t)strtoul(v, NULL, 10);
    uint32_t h = 2166136261u;
    for (const char *p = line; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    return h;
}

/* in=all|rect:x0,y0,x1,y1|disk:cx,cy,r  on=a|b  field=name>v|name<v|name:lo..hi */
bool parse_filter(const Args *a, int from, GenFilter *f, char *err, size_t errcap)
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

bool need_terrain(int t, const char *what, char *err, size_t errcap)
{
    if (t == -3) return set_err(err, errcap, "%s: unknown terrain (use an id from the legend)", what);
    return true;
}

/* Returns 1 handled ok, 0 handled with error, -1 not a generation command. */
