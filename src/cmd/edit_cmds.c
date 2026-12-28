/* edit_cmds.c — primitive editing commands (terrain, rect, place, meta...). */
#include "cmd_internal.h"

static bool cmd_terrain(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 4, "terrain <x> <y> <terrain>", err, errcap) || !ints(a, 1, 2, v, err, errcap) ||
        !terrain_arg(a->argv[3], &t, err, errcap)) return false;
    return terrain_result(edit_set_terrain(r, v[0], v[1], t), cmd, t, err, errcap);
}

static bool cmd_brush(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 5, "brush <x> <y> <radius> <terrain>", err, errcap) || !ints(a, 1, 3, v, err, errcap) ||
        !terrain_arg(a->argv[4], &t, err, errcap)) return false;
    return terrain_result(edit_brush(r, v[0], v[1], v[2], t), cmd, t, err, errcap);
}

static bool cmd_line(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 7, "line <x0> <y0> <x1> <y1> <radius> <terrain>", err, errcap) ||
        !ints(a, 1, 5, v, err, errcap) || !terrain_arg(a->argv[6], &t, err, errcap)) return false;
    return terrain_result(edit_brush_line(r, v[0], v[1], v[2], v[3], v[4], t), cmd, t, err, errcap);
}

static bool cmd_rect(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 6, "rect <x0> <y0> <x1> <y1> <terrain>", err, errcap) || !ints(a, 1, 4, v, err, errcap) ||
        !terrain_arg(a->argv[5], &t, err, errcap)) return false;
    return terrain_result(edit_fill_rect(r, v[0], v[1], v[2], v[3], t), cmd, t, err, errcap);
}

static bool cmd_fill(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 4, "fill <x> <y> <terrain>", err, errcap) || !ints(a, 1, 2, v, err, errcap) ||
        !terrain_arg(a->argv[3], &t, err, errcap)) return false;
    return terrain_result(edit_flood_fill(r, v[0], v[1], t), cmd, t, err, errcap);
}

static bool cmd_noise(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    (void)line;
    TerrainLayer layer = cmd[0] == 'n' ? LAYER_BASE : cmd[0] == 'c' ? LAYER_COVER : LAYER_FEATURE;
    NoiseParams np;
    if (!parse_noise(a, layer, &np, err, errcap)) return false;
    return result(edit_noise(r, layer, &np), cmd, err, errcap);
}

static bool cmd_populate(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    (void)line;
    if (!want(a, 2, "populate <seed> [density=F] [only=deer,wolf,...] [keep]", err, errcap)) return false;
    PopulateParams pp;
    populate_params_default(&pp);
    char *end;
    pp.seed = (uint32_t)strtoul(a->argv[1], &end, 10);
    if (*end) return set_err(err, errcap, "populate: seed must be a non-negative integer");
    for (int i = 2; i < a->argc; i++) {
        char kv[ARG_CAP];
        str_copy(kv, sizeof kv, a->argv[i]);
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
        return set_err(err, errcap, "populate: unknown option '%s'", a->argv[i]);
    }
    return result(edit_populate(r, &pp, NULL), cmd, err, errcap);
}

static bool cmd_place(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    int t = -1;
    (void)line;
    if (!want(a, 4, "place <entity> <x> <y> [key=value ...]", err, errcap) || !ints(a, 2, 2, v, err, errcap))
        return false;
    t = entity_parse(a->argv[1]);
    if (t < 0) return set_err(err, errcap, "unknown entity '%s' (use a glyph or type id from the legend)", a->argv[1]);
    char props[ENTITY_PROPS_CAP] = "";
    for (int i = 4; i < a->argc; i++) {
        char kv[ARG_CAP];
        str_copy(kv, sizeof kv, a->argv[i]);
        char *val = tok_split_kv(kv);
        if (!val) return set_err(err, errcap, "place: property '%s' must be key=value", a->argv[i]);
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

static bool cmd_remove(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 3, "remove <x> <y>", err, errcap) || !ints(a, 1, 2, v, err, errcap)) return false;
    return result(edit_remove_entity_at(r, v[0], v[1]), cmd, err, errcap);
}

static bool cmd_erase(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 4, "erase <x> <y> <radius> [cover,feature,entity|all]", err, errcap) || !ints(a, 1, 3, v, err, errcap))
        return false;
    unsigned layers = a->argc > 4 ? edit_erase_parse(a->argv[4]) : ERASE_ALL;
    if (!layers) return set_err(err, errcap, "erase: layers must be a comma list of cover, feature, entity (or all)");
    return result(edit_erase(r, v[0], v[1], v[2], layers), cmd, err, errcap);
}

static bool cmd_replace(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 7, "replace <x0> <y0> <x1> <y1> <from|any|none> <to|none>", err, errcap) || !ints(a, 1, 4, v, err, errcap))
        return false;
    int from = strcmp(a->argv[5], "any") == 0 ? TERRAIN_ANY : terrain_parse(a->argv[5]);
    int to = terrain_parse(a->argv[6]);
    if (from == -1 && strcmp(a->argv[5], "any") != 0) return set_err(err, errcap, "replace: unknown terrain '%s'", a->argv[5]);
    if (to < 0) return set_err(err, errcap, "replace: unknown terrain '%s'", a->argv[6]);
    EditResult res = edit_replace_rect(r, v[0], v[1], v[2], v[3], from, to);
    if (res == EDIT_ERR_BAD_ARG)
        return set_err(err, errcap, "replace: 'from' and 'to' must be on the same layer (base/cover/feature); "
                                    "the base can't be none; use clear to empty a layer");
    return to != TERRAIN_NONE ? terrain_result(res, cmd, to, err, errcap) : result(res, cmd, err, errcap);
}

static bool cmd_clear(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 5, "clear <x0> <y0> <x1> <y1> [cover,feature,entity|all]", err, errcap) || !ints(a, 1, 4, v, err, errcap))
        return false;
    unsigned layers = a->argc > 5 ? edit_erase_parse(a->argv[5]) : ERASE_ALL;
    if (!layers) return set_err(err, errcap, "clear: layers must be a comma list of cover, feature, entity (or all)");
    return result(edit_erase_rect(r, v[0], v[1], v[2], v[3], layers), cmd, err, errcap);
}

static bool cmd_move(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 5, "move <x0> <y0> <x1> <y1>", err, errcap) || !ints(a, 1, 4, v, err, errcap)) return false;
    return result(edit_move_entity(r, v[0], v[1], v[2], v[3]), cmd, err, errcap);
}

static bool cmd_prop(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 4, "prop <x> <y> <key> <value>", err, errcap) || !ints(a, 1, 2, v, err, errcap)) return false;
    return result(edit_set_entity_prop(r, v[0], v[1], a->argv[3], a->argc > 4 ? a->argv[4] : ""), cmd, err, errcap);
}

static bool cmd_spawn(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 3, "spawn <x> <y>", err, errcap) || !ints(a, 1, 2, v, err, errcap)) return false;
    return result(edit_set_spawn(r, v[0], v[1]), cmd, err, errcap);
}

static bool cmd_meta(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    (void)line;
    if (!want(a, 3, "meta <name|biome|description> <text...>", err, errcap)) return false;
    /* take the raw remainder so unquoted multi-word text works */
    char text[ARG_CAP];
    str_copy(text, sizeof text, a->rest[2]);
    char *s = str_trim(text);
    size_t n = strlen(s);
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { s[n - 1] = '\0'; s++; }
    return result(edit_set_meta(r, a->argv[1], s), cmd, err, errcap);
}

const CmdDef CMD_EDIT[] = {
    { "terrain", cmd_terrain, "terrain <x> <y> <terrain>" },
    { "brush", cmd_brush, "brush <x> <y> <radius> <terrain>" },
    { "line", cmd_line, "line <x0> <y0> <x1> <y1> <radius> <terrain>" },
    { "rect", cmd_rect, "rect <x0> <y0> <x1> <y1> <terrain>" },
    { "fill", cmd_fill, "fill <x> <y> <terrain>" },
    { "noise", cmd_noise, "noise <seed> <scale> <base>:<weight> ... [octaves=N] [persistence=P]" },
    { "cover_noise", cmd_noise, "cover_noise <seed> <scale> <cover|none>:<weight> ... [octaves=N]" },
    { "feature_noise", cmd_noise, "feature_noise <seed> <scale> <feature|none>:<weight> ... [octaves=N]" },
    { "populate", cmd_populate, "populate <seed> [density=F] [only=deer,wolf,...] [keep]" },
    { "place", cmd_place, "place <entity> <x> <y> [key=value ...]" },
    { "remove", cmd_remove, "remove <x> <y>" },
    { "erase", cmd_erase, "erase <x> <y> <radius> [cover,feature,entity|all]" },
    { "replace", cmd_replace, "replace <x0> <y0> <x1> <y1> <from|any|none> <to|none>" },
    { "clear", cmd_clear, "clear <x0> <y0> <x1> <y1> [cover,feature,entity|all]" },
    { "move", cmd_move, "move <x0> <y0> <x1> <y1>" },
    { "prop", cmd_prop, "prop <x> <y> <key> <value>" },
    { "spawn", cmd_spawn, "spawn <x> <y>" },
    { "meta", cmd_meta, "meta <name|biome|description> <text...>" },
    { NULL, NULL, NULL },
};
