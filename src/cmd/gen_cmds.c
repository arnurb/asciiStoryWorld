/* gen_cmds.c — generation tool commands (bands, path, building, dress, connect...). */
#include "cmd_internal.h"

static bool cmd_field(CMD_PARAMS)
{
    (void)r;
    if (!want(a, 3, "field <name> <scale> [octaves=3] [seed=N]", err, errcap)) return 0;
    if (gen_field(a->argv[1], strtof(a->argv[2], NULL), opt_int(a, 3, "octaves", 3), cmd_seed(a, 3, line)) < 0)
        return set_err(err, errcap, "field: too many fields (max %d)", GEN_MAX_FIELDS), 0;
    return 1;
}

static bool cmd_bands(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    (void)line;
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

static bool cmd_scatter(CMD_PARAMS)
{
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

static bool cmd_path(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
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
    return result(gen_path(r, pts, n, type, opt_int(a, i, "width", 1), opt_int(a, i, "wobble", 0), flag(a, i, "clear"),
                              flag(a, i, "wear"), bank, opt_int(a, i, "bank_width", 1), flag(a, i, "route"), cmd_seed(a, i, line)),
                  cmd, err, errcap);
}

static bool cmd_outline(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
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

static bool cmd_exits(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    if (!want(a, 2, "exits <sides e.g. nsw> [type=dirt] [width=2] [wobble=2] [from=x,y] [seed=N]", err, errcap)) return 0;
    int fx = REGION_W / 2, fy = REGION_H / 2;
    const char *from = opt(a, 2, "from");
    if (from && sscanf(from, "%d,%d", &fx, &fy) != 2) return set_err(err, errcap, "exits: from=x,y"), 0;
    int type = opt_terrain(a, 2, "type", TER_DIRT);
    if (!need_terrain(type, "exits type", err, errcap)) return 0;
    return result(gen_exits(r, a->argv[1], fx, fy, type, opt_int(a, 2, "width", 2), opt_int(a, 2, "wobble", 2),
                            cmd_seed(a, 2, line)), cmd, err, errcap);
}

static bool cmd_blob(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    bool blob = cmd[0] == 'b';
    if (!want(a, 5, blob ? "blob <cx> <cy> <r> <terrain> [jitter=0.3] [seed=N]" : "ring <cx> <cy> <r> <terrain> [gaps=0] [seed=N]",
              err, errcap) || !ints(a, 1, 3, v, err, errcap)) return 0;
    int t;
    if (!terrain_arg(a->argv[4], &t, err, errcap)) return 0;
    EditResult res = blob ? gen_blob(r, v[0], v[1], v[2], t, opt_float(a, 5, "jitter", 0.3f), cmd_seed(a, 5, line))
                          : gen_ring(r, v[0], v[1], v[2], t, opt_int(a, 5, "gaps", 0), cmd_seed(a, 5, line));
    return result(res, cmd, err, errcap);
}

static bool cmd_building(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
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
    EditResult res = gen_building(r, sh, ns, wall, floor, d, flag(a, opt_from, "locked"), opt_int(a, opt_from, "windows", 0),
                                     win, !flag(a, opt_from, "nojoin"), cmd_seed(a, opt_from, line), NULL, NULL);
    if (res == EDIT_ERR_CONSTRAINT && gen_last_error[0]) return set_err(err, errcap, "building: %s", gen_last_error), 0;
    return result(res, cmd, err, errcap);
}

static bool cmd_partition(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    if (!want(a, 5, "partition <x0> <y0> <x1> <y1> [walls=wood_wall] [doors=1] [seed=N]", err, errcap) ||
        !ints(a, 1, 4, v, err, errcap)) return 0;
    int wall = opt_terrain(a, 5, "walls", TER_WOOD_WALL);
    if (!need_terrain(wall, "walls", err, errcap)) return 0;
    return result(gen_partition(r, v[0], v[1], v[2], v[3], wall, opt_int(a, 5, "doors", 1), cmd_seed(a, 5, line)), cmd, err, errcap);
}

static bool cmd_dress(CMD_PARAMS)
{
    int v[8] = { 0 };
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

static bool cmd_mirror(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    (void)line;
    if (!want(a, 5, "mirror <x0> <y0> <x1> <y1> [axis=x|y|both]", err, errcap) || !ints(a, 1, 4, v, err, errcap)) return 0;
    const char *ax = opt(a, 5, "axis");
    char c = !ax || strcmp(ax, "x") == 0 ? 'x' : strcmp(ax, "y") == 0 ? 'y' : strcmp(ax, "both") == 0 ? 'b' : 0;
    if (!c) return set_err(err, errcap, "mirror: axis= must be x, y or both"), 0;
    return result(gen_mirror(r, v[0], v[1], v[2], v[3], c), cmd, err, errcap);
}

static bool cmd_run(CMD_PARAMS)
{
    (void)line;
    if (!want(a, 2, "run <script file>", err, errcap)) return 0;
    char *text = file_read_all(a->argv[1], NULL);
    if (!text) return set_err(err, errcap, "run: cannot read %s", a->argv[1]), 0;
    EditScriptReport rep;
    edit_cmd_exec_script(r, text, &rep);
    free(text);
    if (rep.failed) return set_err(err, errcap, "run: %d ok, %d failed; %s", rep.executed, rep.failed, rep.first_error), 0;
    return 1;
}

static bool cmd_connect(CMD_PARAMS)
{
    (void)line;
    (void)err;
    (void)errcap;
    gen_connect(r, opt_int(a, 1, "min", 4));
    return 1;
}

static bool cmd_ruin(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    if (!want(a, 5, "ruin <x0> <y0> <x1> <y1> [walls=stone_wall] [floor=none] [decay=0.4] [seed=N]", err, errcap) ||
        !ints(a, 1, 4, v, err, errcap)) return 0;
    int wall = opt_terrain(a, 5, "walls", TER_STONE_WALL), floor = opt_terrain(a, 5, "floor", -1);
    if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
    return result(gen_ruin(r, v[0], v[1], v[2], v[3], wall, floor, opt_float(a, 5, "decay", 0.4f), cmd_seed(a, 5, line)),
                  cmd, err, errcap);
}

static bool cmd_maze(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    if (!want(a, 5, "maze <x0> <y0> <x1> <y1> [cell=3] [walls=stone_wall] [floor=none] [braid=0.05] [entrance=auto|n|s|e|w] [seed=N]",
              err, errcap) || !ints(a, 1, 4, v, err, errcap)) return 0;
    int wall = opt_terrain(a, 5, "walls", TER_STONE_WALL), floor = opt_terrain(a, 5, "floor", -1);
    if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
    DoorSide e = gen_door_side_parse(opt(a, 5, "entrance"));
    if ((int)e < 0 || e == DOOR_NONE) return set_err(err, errcap, "entrance= must be auto, n, s, e or w"), 0;
    return result(gen_maze(r, v[0], v[1], v[2], v[3], opt_int(a, 5, "cell", 3), wall, floor, opt_float(a, 5, "braid", 0.05f),
                           e, cmd_seed(a, 5, line), NULL, NULL, NULL, NULL), cmd, err, errcap);
}

static bool cmd_cave(CMD_PARAMS)
{
    const char *cmd = a->argv[0];
    int v[8] = { 0 };
    if (!want(a, 5, "cave <x0> <y0> <x1> <y1> [walls=rock_wall] [floor=stone] [fill=0.45] [steps=4] [seed=N]", err, errcap) ||
        !ints(a, 1, 4, v, err, errcap)) return 0;
    int wall = opt_terrain(a, 5, "walls", TER_ROCK_WALL), floor = opt_terrain(a, 5, "floor", TER_STONE);
    if (!need_terrain(wall, "walls", err, errcap) || !need_terrain(floor, "floor", err, errcap)) return 0;
    return result(gen_cave(r, v[0], v[1], v[2], v[3], wall, floor, opt_float(a, 5, "fill", 0.45f), opt_int(a, 5, "steps", 4),
                           cmd_seed(a, 5, line)), cmd, err, errcap);
}

const CmdDef CMD_GEN[] = {
    { "field", cmd_field, "field <name> <scale> [octaves=3] [seed=N]" },
    { "bands", cmd_bands, "bands <field> <th>:<terrain|keep> ... [in=..] [on=..] [fade=N]" },
    { "scatter", cmd_scatter, "scatter <terrain|entity> <prob> [in=..] [on=..] [field=..] [spacing=N] [max=N] [seed=N]" },
    { "path", cmd_path, "path <x,y> <x,y> ... [type=dirt] [width=1] [wobble=0] [clear] [wear] [bank=sand] [bank_width=1] [route] [seed=N]" },
    { "outline", cmd_outline, "outline <x> <y> <terrain> [inner|outer]   or   outline <x0> <y0> <x1> <y1> <terrain>" },
    { "exits", cmd_exits, "exits <sides e.g. nsw> [type=dirt] [width=2] [wobble=2] [from=x,y] [seed=N]" },
    { "blob", cmd_blob, "blob <cx> <cy> <r> <terrain> [jitter=0.3] [seed=N]" },
    { "ring", cmd_blob, "ring <cx> <cy> <r> <terrain> [gaps=0] [seed=N]" },
    { "building", cmd_building, "building <x0> <y0> <x1> <y1> [shape=rect|L|T|U|cross|round] | rect:x0,y0,x1,y1 circle:cx,cy,r ... [walls=] [floor=] [door=auto|n|s|e|w|none] [locked] [windows=N] [window=<type>] [nojoin] [seed=N]" },
    { "partition", cmd_partition, "partition <x0> <y0> <x1> <y1> [walls=wood_wall] [doors=1] [seed=N]" },
    { "dress", cmd_dress, "dress <x0> <y0> <x1> <y1> <entity>[:count][@wall|@center|@corner|@near|@near:<entity>|@rows|@any] ... [seed=N]" },
    { "mirror", cmd_mirror, "mirror <x0> <y0> <x1> <y1> [axis=x|y|both]" },
    { "run", cmd_run, "run <script file>" },
    { "connect", cmd_connect, "connect [min=4]" },
    { "ruin", cmd_ruin, "ruin <x0> <y0> <x1> <y1> [walls=stone_wall] [floor=none] [decay=0.4] [seed=N]" },
    { "maze", cmd_maze, "maze <x0> <y0> <x1> <y1> [cell=3] [walls=stone_wall] [floor=none] [braid=0.05] [entrance=auto|n|s|e|w] [seed=N]" },
    { "cave", cmd_cave, "cave <x0> <y0> <x1> <y1> [walls=rock_wall] [floor=stone] [fill=0.45] [steps=4] [seed=N]" },
    { NULL, NULL, NULL },
};
