#include "edit_cmd.h"

#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../core/util.h"
#include "ecology.h"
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

bool edit_cmd_exec(Region *r, const char *line, char *err, size_t errcap)
{
    Args a;
    split_args(line, &a);
    if (a.argc == 0 || a.argv[0][0] == '#') return true;
    const char *cmd = a.argv[0];
    int v[6] = { 0 }, t = -1;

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

void edit_cmd_exec_script(Region *r, const char *script, EditScriptReport *rep)
{
    memset(rep, 0, sizeof *rep);
    const char *p = script;
    int line_no = 0;
    char line[2048], err[200];
    while (*p) {
        size_t n = strcspn(p, "\n");
        size_t copy = n < sizeof line - 1 ? n : sizeof line - 1;
        memcpy(line, p, copy);
        line[copy] = '\0';
        p += n;
        if (*p == '\n') p++;
        line_no++;
        char *s = str_trim(line);
        if (!*s || s[0] == '#' || is_md_fence(s)) continue;
        if (edit_cmd_exec(r, s, err, sizeof err)) {
            rep->executed++;
        } else {
            rep->failed++;
            if (!rep->first_error[0]) snprintf(rep->first_error, sizeof rep->first_error, "line %d: %s", line_no, err);
        }
    }
}
