/*
 * tools.c — the editor's generation Tools panel (key T).
 *
 * Each tool is a row in TOOLS: a command name, a mouse GESTURE that supplies
 * coordinates, and PARAMS that become key=value options. Using a tool builds
 * the exact text command (gen_tools via edit_cmd) a narrative director would
 * issue, runs it as one undo step, and shows it in the status bar — so what
 * you try here is what a model can do.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../world/gen_tools.h"
#include "../world/registry.h"
#include "app.h"

#define PANEL_X 800
#define PX0 (PANEL_X + 14)
#define PANEL_W (GFX_W - PANEL_X)

typedef enum { TP_INT, TP_FLOAT, TP_TERRAIN, TP_ANY, TP_ENUM, TP_BOOL } ParamKind;
typedef enum { G_RECT, G_LINE, G_POLY, G_CIRCLE, G_POINT, G_GLOBAL } Gesture;

/* Terrain-param encoding in tool_val: -2 keep, -1 none, 0.. terrain, 1000+ entity. */
#define TV_KEEP (-2)
#define TV_NONE (-1)
#define TV_ENT 1000

typedef struct {
    const char *key;      /* option name in the command ("" = special) */
    ParamKind kind;
    float def, min, max, step;
    const char *opts;     /* enum options, '|' separated; for terrains: "none" / "keep" allowed */
} ToolParam;

typedef struct {
    const char *label;
    const char *cmd;
    Gesture g;
    const char *help;
    int n;
    ToolParam p[TOOL_MAX_PARAMS];
} ToolDef;

static const ToolDef TOOLS[] = {
    { "Bands", "bands", G_GLOBAL, "Noise field -> terrain by value band (whole map, or the selection). Click Apply.", 10,
      { { "scale", TP_INT, 12, 3, 40, 1, 0 }, { "octaves", TP_INT, 3, 1, 6, 1, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 },
        { "t1", TP_TERRAIN, TER_DEEP, 0, 0, 0, "keep" }, { "th1", TP_FLOAT, 0.2f, 0, 1, 0.05f, 0 },
        { "t2", TP_TERRAIN, TER_WATER, 0, 0, 0, "keep" }, { "th2", TP_FLOAT, 0.32f, 0, 1, 0.05f, 0 },
        { "t3", TP_TERRAIN, TER_SAND, 0, 0, 0, "keep" }, { "th3", TP_FLOAT, 0.4f, 0, 1, 0.05f, 0 },
        { "t4", TP_TERRAIN, TV_KEEP, 0, 0, 0, "keep" } } },
    { "Scatter", "scatter", G_GLOBAL, "Scatter a terrain or entity (whole map or selection), optionally only on a terrain.", 6,
      { { "what", TP_ANY, TER_TREE, 0, 0, 0, 0 }, { "prob", TP_FLOAT, 0.1f, 0, 1, 0.02f, 0 },
        { "on", TP_TERRAIN, TV_NONE, 0, 0, 0, "none" }, { "spacing", TP_INT, 0, 0, 10, 1, 0 },
        { "max", TP_INT, 0, 0, 300, 5, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "River", "river", G_LINE, "Drag from source to mouth. Bridges are laid at 'crossings' points.", 7,
      { { "kind", TP_TERRAIN, TER_WATER, 0, 0, 0, 0 }, { "width", TP_INT, 3, 1, 9, 1, 0 }, { "wobble", TP_INT, 4, 0, 12, 1, 0 },
        { "bank", TP_TERRAIN, TER_SAND, 0, 0, 0, "none" }, { "bank_width", TP_INT, 1, 0, 3, 1, 0 },
        { "crossings", TP_INT, 1, 0, 5, 1, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Path", "path", G_POLY, "Click waypoints, right-click (or Enter) to finish. 'clear' cuts trees, 'wear' removes grass.", 6,
      { { "type", TP_TERRAIN, TER_DIRT, 0, 0, 0, "none" }, { "width", TP_INT, 2, 1, 5, 1, 0 }, { "wobble", TP_INT, 1, 0, 5, 1, 0 },
        { "clear", TP_BOOL, 1, 0, 1, 1, 0 }, { "wear", TP_BOOL, 1, 0, 1, 1, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Exits", "exits", G_POINT, "Click the hub point; trails run from it to the chosen map edges.", 8,
      { { "n", TP_BOOL, 1, 0, 1, 1, 0 }, { "s", TP_BOOL, 1, 0, 1, 1, 0 }, { "e", TP_BOOL, 1, 0, 1, 1, 0 },
        { "w", TP_BOOL, 1, 0, 1, 1, 0 }, { "type", TP_TERRAIN, TER_DIRT, 0, 0, 0, 0 }, { "width", TP_INT, 2, 1, 4, 1, 0 },
        { "wobble", TP_INT, 2, 0, 5, 1, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Blob", "blob", G_CIRCLE, "Drag from the centre to set the radius. A ragged disk.", 3,
      { { "type", TP_TERRAIN, TER_WATER, 0, 0, 0, 0 }, { "jitter", TP_FLOAT, 0.3f, 0, 1, 0.05f, 0 },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Ring", "ring", G_CIRCLE, "Drag from the centre. A circle outline with gaps.", 3,
      { { "type", TP_TERRAIN, TER_BOULDER, 0, 0, 0, 0 }, { "gaps", TP_INT, 1, 0, 8, 1, 0 },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Frame", "frame", G_RECT, "Drag a rectangle; its outline becomes the material.", 1,
      { { "type", TP_TERRAIN, TER_FENCE, 0, 0, 0, 0 } } },
    { "Frame area", "frame_region", G_POINT, "Click inside an area: its edge (or the ring outside it) becomes the material.", 2,
      { { "type", TP_TERRAIN, TER_WALL, 0, 0, 0, 0 }, { "outer", TP_BOOL, 0, 0, 1, 1, 0 } } },
    { "Building", "building", G_RECT, "Drag the footprint. Door 'auto' faces open ground / roads / the map centre.", 7,
      { { "walls", TP_TERRAIN, TER_WOODWALL, 0, 0, 0, 0 }, { "floor", TP_TERRAIN, TER_FLOOR, 0, 0, 0, "none" },
        { "door", TP_ENUM, 0, 0, 5, 1, "auto|n|s|e|w|none" }, { "locked", TP_BOOL, 0, 0, 1, 1, 0 },
        { "windows", TP_INT, 2, 0, 10, 1, 0 }, { "furnish", TP_ENUM, 1, 0, 10, 1, "none|house|tavern|library|smithy|storage|barracks|throne|kitchen|shrine|auto" },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Floorplan", "floorplan", G_RECT, "Drag a large footprint: split into rooms with doors, furnished.", 6,
      { { "walls", TP_TERRAIN, TER_WALL, 0, 0, 0, 0 }, { "floor", TP_TERRAIN, TER_FLOOR, 0, 0, 0, "none" },
        { "room", TP_INT, 4, 2, 10, 1, 0 }, { "door", TP_ENUM, 0, 0, 5, 1, "auto|n|s|e|w|none" },
        { "furnish", TP_ENUM, 10, 0, 10, 1, "none|house|tavern|library|smithy|storage|barracks|throne|kitchen|shrine|auto" },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Ruin", "ruin", G_RECT, "Drag a footprint: decayed walls, broken sections, rubble.", 4,
      { { "walls", TP_TERRAIN, TER_WALL, 0, 0, 0, 0 }, { "floor", TP_TERRAIN, TV_NONE, 0, 0, 0, "none" },
        { "decay", TP_FLOAT, 0.4f, 0, 1, 0.05f, 0 }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Maze", "maze", G_RECT, "Drag the area. One entrance, as far as possible from the centre goal.", 6,
      { { "cell", TP_INT, 3, 2, 6, 1, 0 }, { "walls", TP_TERRAIN, TER_WALL, 0, 0, 0, 0 },
        { "floor", TP_TERRAIN, TV_NONE, 0, 0, 0, "none" }, { "braid", TP_FLOAT, 0.05f, 0, 0.5f, 0.05f, 0 },
        { "entrance", TP_ENUM, 0, 0, 4, 1, "auto|n|s|e|w" }, { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Cave", "cave", G_RECT, "Drag the area: cellular-automata caverns, one connected cave.", 5,
      { { "walls", TP_TERRAIN, TER_CAVEWALL, 0, 0, 0, 0 }, { "floor", TP_TERRAIN, TER_STONE, 0, 0, 0, "none" },
        { "fill", TP_FLOAT, 0.45f, 0.3f, 0.6f, 0.01f, 0 }, { "steps", TP_INT, 4, 1, 8, 1, 0 },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Furnish", "furnish", G_RECT, "Drag over a room's interior: place furniture by preset.", 2,
      { { "preset", TP_ENUM, 1, 0, 10, 1, "none|house|tavern|library|smithy|storage|barracks|throne|kitchen|shrine|auto" },
        { "seed", TP_INT, 0, 0, 999999, 1, 0 } } },
    { "Validate", "validate", G_GLOBAL, "Reachability from the spawn and entities you can't get to. Click Apply.", 0, { { 0 } } },
};
#define N_TOOLS ((int)(sizeof TOOLS / sizeof TOOLS[0]))
_Static_assert(sizeof TOOLS / sizeof TOOLS[0] <= TOOL_MAX, "TOOL_MAX too small");

void tools_init(Editor *e)
{
    e->tool = 0;
    e->tool_pick = -1;
    for (int t = 0; t < N_TOOLS; t++)
        for (int i = 0; i < TOOLS[t].n; i++) e->tool_val[t][i] = TOOLS[t].p[i].def;
}

/* ---- value formatting ---------------------------------------------------- */
static const char *enum_opt(const char *opts, int idx, char *buf, size_t cap)
{
    int i = 0;
    for (const char *p = opts; p && *p; i++) {
        size_t n = strcspn(p, "|");
        if (i == idx) {
            snprintf(buf, cap, "%.*s", (int)n, p);
            return buf;
        }
        p += n + (p[n] == '|');
    }
    snprintf(buf, cap, "?");
    return buf;
}

static const char *val_name(int v, char *buf, size_t cap)
{
    if (v == TV_KEEP) snprintf(buf, cap, "keep");
    else if (v == TV_NONE) snprintf(buf, cap, "none");
    else if (v >= TV_ENT) snprintf(buf, cap, "%s", ENTITY_DEFS[v - TV_ENT].id);
    else snprintf(buf, cap, "%s", TERRAIN_DEFS[v].id);
    return buf;
}

static const char *param_text(const ToolParam *p, float v, char *buf, size_t cap)
{
    switch (p->kind) {
    case TP_INT: snprintf(buf, cap, "%d", (int)v); break;
    case TP_FLOAT: snprintf(buf, cap, "%.2f", v); break;
    case TP_BOOL: snprintf(buf, cap, "%s", v != 0 ? "yes" : "no"); break;
    case TP_ENUM: enum_opt(p->opts, (int)v, buf, cap); break;
    case TP_TERRAIN: case TP_ANY: val_name((int)v, buf, cap); break;
    }
    return buf;
}

/* Append " key=value" (or bare flag) for each param except skipped ones. */
static void append_params(char *out, size_t cap, const ToolDef *td, const float *val, const char *skip)
{
    char buf[64];
    for (int i = 0; i < td->n; i++) {
        const ToolParam *p = &td->p[i];
        if (skip && strstr(skip, p->key)) continue;
        size_t n = strlen(out);
        if (p->kind == TP_BOOL) {
            if (val[i] != 0) snprintf(out + n, cap - n, " %s", p->key);
            continue;
        }
        if (strcmp(p->key, "seed") == 0 && (int)val[i] == 0) continue; /* 0 = derive from the command */
        snprintf(out + n, cap - n, " %s=%s", p->key, param_text(p, val[i], buf, sizeof buf));
    }
}

static void sel_in(const Editor *e, char *out, size_t cap)
{
    out[0] = '\0';
    if (!e->has_sel) return;
    int x0 = SDL_min(e->sel_x0, e->sel_x1), x1 = SDL_max(e->sel_x0, e->sel_x1);
    int y0 = SDL_min(e->sel_y0, e->sel_y1), y1 = SDL_max(e->sel_y0, e->sel_y1);
    snprintf(out, cap, " in=rect:%d,%d,%d,%d", x0, y0, x1, y1);
}

/* ---- running a tool ------------------------------------------------------ */
static void run_tool(App *a)
{
    Editor *e = &a->editor;
    const ToolDef *td = &TOOLS[e->tool];
    const float *val = e->tool_val[e->tool];
    static char c1[1024], c2[1024];
    const char *cmds[2] = { c1, c2 };
    int n = 1;
    char buf[64], in[64];
    int x0 = SDL_min(e->g_x0, e->g_x1), x1 = SDL_max(e->g_x0, e->g_x1);
    int y0 = SDL_min(e->g_y0, e->g_y1), y1 = SDL_max(e->g_y0, e->g_y1);
    sel_in(e, in, sizeof in);

    if (strcmp(td->cmd, "validate") == 0) {
        char msg[512];
        gen_validate_text(a->region, msg, sizeof msg);
        app_set_status(a, false, "%s", msg);
        return;
    }
    if (strcmp(td->cmd, "bands") == 0) {
        char b1[32], b2[32], b3[32], b4[32];
        snprintf(c1, sizeof c1, "field tool %d octaves=%d", (int)val[0], (int)val[1]);
        if ((int)val[2]) { size_t k = strlen(c1); snprintf(c1 + k, sizeof c1 - k, " seed=%d", (int)val[2]); }
        snprintf(c2, sizeof c2, "bands tool %.2f:%s %.2f:%s %.2f:%s 1.0:%s%s", val[4], val_name((int)val[3], b1, sizeof b1),
                 val[6], val_name((int)val[5], b2, sizeof b2), val[8], val_name((int)val[7], b3, sizeof b3),
                 val_name((int)val[9], b4, sizeof b4), in);
        n = 2;
    } else if (strcmp(td->cmd, "scatter") == 0) {
        snprintf(c1, sizeof c1, "scatter %s %.3f", val_name((int)val[0], buf, sizeof buf), val[1]);
        append_params(c1, sizeof c1, td, val, "what prob on");
        if ((int)val[2] != TV_NONE) { size_t k = strlen(c1); snprintf(c1 + k, sizeof c1 - k, " on=%s", val_name((int)val[2], buf, sizeof buf)); }
        size_t k = strlen(c1);
        snprintf(c1 + k, sizeof c1 - k, "%s", in);
    } else if (strcmp(td->cmd, "exits") == 0) {
        char sides[5] = "";
        int ns = 0;
        for (int i = 0; i < 4; i++) /* params 0..3 are n, s, e, w */
            if (val[i] != 0) sides[ns++] = td->p[i].key[0];
        sides[ns] = '\0';
        if (!sides[0]) { app_set_status(a, true, "Exits: enable at least one side."); return; }
        snprintf(c1, sizeof c1, "exits %s from=%d,%d", sides, e->g_x0, e->g_y0);
        append_params(c1, sizeof c1, td, val, "n s e w");
    } else if (td->g == G_POLY) {
        snprintf(c1, sizeof c1, "%s", td->cmd);
        for (int i = 0; i < e->g_n; i++) {
            size_t k = strlen(c1);
            snprintf(c1 + k, sizeof c1 - k, " %d,%d", e->g_pts[2 * i], e->g_pts[2 * i + 1]);
        }
        append_params(c1, sizeof c1, td, val, NULL);
    } else if (td->g == G_CIRCLE) {
        int dx = e->g_x1 - e->g_x0, dy = e->g_y1 - e->g_y0;
        int rad = SDL_max(1, (int)(SDL_sqrtf((float)(dx * dx + dy * dy)) + 0.5f));
        snprintf(c1, sizeof c1, "%s %d %d %d %s", td->cmd, e->g_x0, e->g_y0, rad, val_name((int)val[0], buf, sizeof buf));
        append_params(c1, sizeof c1, td, val, "type");
    } else if (td->g == G_LINE) {
        snprintf(c1, sizeof c1, "%s %d %d %d %d", td->cmd, e->g_x0, e->g_y0, e->g_x1, e->g_y1);
        append_params(c1, sizeof c1, td, val, NULL);
    } else if (td->g == G_POINT) { /* frame_region */
        snprintf(c1, sizeof c1, "%s %d %d %s", td->cmd, e->g_x0, e->g_y0, val_name((int)val[0], buf, sizeof buf));
        append_params(c1, sizeof c1, td, val, "type");
    } else if (strcmp(td->cmd, "frame") == 0) {
        snprintf(c1, sizeof c1, "frame %d %d %d %d %s", x0, y0, x1, y1, val_name((int)val[0], buf, sizeof buf));
    } else if (strcmp(td->cmd, "furnish") == 0) {
        snprintf(c1, sizeof c1, "furnish %d %d %d %d %s", x0, y0, x1, y1, enum_opt(td->p[0].opts, (int)val[0], buf, sizeof buf));
        append_params(c1, sizeof c1, td, val, "preset");
    } else { /* rect tools */
        snprintf(c1, sizeof c1, "%s %d %d %d %d", td->cmd, x0, y0, x1, y1);
        append_params(c1, sizeof c1, td, val, NULL);
    }
    editor_run_commands(a, cmds, n);
}

/* ---- panel ---------------------------------------------------------------- */
void tools_draw_panel(App *a, int y)
{
    Editor *e = &a->editor;
    Gfx *g = &a->gfx;
    char buf[96];
    /* tool buttons: 4 per row */
    for (int t = 0; t < N_TOOLS; t++) {
        int bx = PX0 + (t % 4) * 113, by = y + (t / 4) * 24;
        if (editor_ui_button(a, bx, by, 109, 21, TOOLS[t].label, e->tool == t)) {
            e->tool = t;
            e->tool_pick = -1;
            e->g_active = false;
            e->g_n = 0;
        }
    }
    y += ((N_TOOLS + 3) / 4) * 24 + 4;
    const ToolDef *td = &TOOLS[e->tool];
    float *val = e->tool_val[e->tool];
    y += gfx_text_wrap(g, PX0, y, PANEL_W - 28, td->help, COL_DIM) + 4;
    for (int i = 0; i < td->n; i++) {
        const ToolParam *p = &td->p[i];
        gfx_text(g, PX0, y + 1, p->key, COL_TEXT);
        param_text(p, val[i], buf, sizeof buf);
        if (p->kind == TP_TERRAIN || p->kind == TP_ANY) {
            int v = (int)val[i];
            if (v >= 0) {
                PaletteEntry pe = { v >= TV_ENT ? PAL_ENTITY : PAL_TERRAIN, v >= TV_ENT ? v - TV_ENT : v };
                editor_draw_palette_icon(a, &pe, PX0 + 110, y, 20);
            }
            bool picking = e->tool_pick == i;
            if (editor_ui_button(a, PX0 + 136, y, 190, 20, picking ? "click palette..." : buf, picking))
                e->tool_pick = picking ? -1 : i;
            if (p->opts && editor_ui_button(a, PX0 + 332, y, 60, 20, p->opts, false)) /* none / keep */
                val[i] = strcmp(p->opts, "keep") == 0 ? TV_KEEP : TV_NONE;
        } else if (p->kind == TP_BOOL || p->kind == TP_ENUM) {
            if (editor_ui_button(a, PX0 + 110, y, 150, 20, buf, p->kind == TP_BOOL && val[i] != 0)) {
                if (p->kind == TP_BOOL) val[i] = val[i] != 0 ? 0 : 1;
                else val[i] = (int)val[i] + 1 > (int)p->max ? 0 : (int)val[i] + 1;
            }
        } else {
            if (editor_ui_button(a, PX0 + 110, y, 22, 20, "-", false)) val[i] = SDL_max(p->min, val[i] - p->step);
            gfx_text(g, PX0 + 140, y + 1, buf, COL_ACCENT);
            if (editor_ui_button(a, PX0 + 210, y, 22, 20, "+", false)) val[i] = SDL_min(p->max, val[i] + p->step);
            if (strcmp(p->key, "seed") == 0 && editor_ui_button(a, PX0 + 240, y, 90, 20, "random", false)) {
                uint32_t st = SDL_GetTicks() * 2654435761u;
                val[i] = (float)(rng_next(&st) % 999999u + 1);
            }
        }
        y += 22;
    }
    y += 4;
    if (td->g == G_GLOBAL) {
        if (editor_ui_button(a, PX0, y, 120, 22, "Apply", false)) run_tool(a);
        gfx_text(g, PX0 + 130, y + 2, e->has_sel ? "(inside the selection)" : "(whole map)", COL_DIM);
    } else {
        static const char *how[] = { "drag a rectangle", "drag start -> end", "click points, right-click to finish",
                                     "drag centre -> radius", "click a point", "" };
        snprintf(buf, sizeof buf, "On the map: %s", how[td->g]);
        gfx_text(g, PX0, y + 2, buf, COL_ACCENT);
    }
}

/* ---- map interaction ------------------------------------------------------ */
bool tools_palette_pick(App *a, const PaletteEntry *p)
{
    Editor *e = &a->editor;
    if (!e->tools_open || e->tool_pick < 0) return false;
    const ToolParam *tp = &TOOLS[e->tool].p[e->tool_pick];
    if (p->kind == PAL_TERRAIN) e->tool_val[e->tool][e->tool_pick] = (float)p->id;
    else if (p->kind == PAL_ENTITY && tp->kind == TP_ANY) e->tool_val[e->tool][e->tool_pick] = (float)(TV_ENT + p->id);
    else { app_set_status(a, true, "This parameter takes a terrain."); return true; }
    e->tool_pick = -1;
    return true;
}

bool tools_key(App *a, SDL_Keycode key)
{
    Editor *e = &a->editor;
    if (!e->tools_open) return false;
    if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && TOOLS[e->tool].g == G_POLY && e->g_n >= 2) {
        run_tool(a);
        e->g_n = 0;
        return true;
    }
    if (key == SDLK_ESCAPE && (e->g_active || e->g_n || e->tool_pick >= 0)) {
        e->g_active = false;
        e->g_n = 0;
        e->tool_pick = -1;
        return true;
    }
    return false;
}

bool tools_map_event(App *a, const SDL_Event *ev, int tx, int ty, bool on_map)
{
    Editor *e = &a->editor;
    if (!e->tools_open) return false;
    Gesture g = TOOLS[e->tool].g;
    if (g == G_GLOBAL) return false; /* map stays paintable; Apply runs it */
    if (ev->type == SDL_MOUSEBUTTONDOWN && on_map) {
        if (g == G_POLY) {
            if (ev->button.button == SDL_BUTTON_RIGHT) {
                if (e->g_n >= 2) run_tool(a);
                e->g_n = 0;
            } else if (e->g_n < 32) {
                e->g_pts[2 * e->g_n] = tx;
                e->g_pts[2 * e->g_n + 1] = ty;
                e->g_n++;
            }
            return true;
        }
        if (ev->button.button != SDL_BUTTON_LEFT) return true;
        e->g_x0 = e->g_x1 = tx;
        e->g_y0 = e->g_y1 = ty;
        if (g == G_POINT) { run_tool(a); return true; }
        e->g_active = true;
        return true;
    }
    if (ev->type == SDL_MOUSEMOTION && e->g_active && on_map) {
        e->g_x1 = tx;
        e->g_y1 = ty;
        return true;
    }
    if (ev->type == SDL_MOUSEBUTTONUP && e->g_active && ev->button.button == SDL_BUTTON_LEFT) {
        e->g_active = false;
        run_tool(a);
        return true;
    }
    return ev->type == SDL_MOUSEBUTTONDOWN && on_map;
}

void tools_draw_overlay(App *a, int px)
{
    Editor *e = &a->editor;
    if (!e->tools_open) return;
    Gfx *g = &a->gfx;
    Gesture gs = TOOLS[e->tool].g;
    SDL_Color c = COL_ACCENT;
    if (gs == G_POLY && e->g_n) {
        for (int i = 0; i < e->g_n; i++) {
            int x = e->g_pts[2 * i], y = e->g_pts[2 * i + 1];
            gfx_outline(g, x * px, y * px, px, px, c);
            if (i) {
                int x0 = e->g_pts[2 * i - 2], y0 = e->g_pts[2 * i - 1];
                SDL_SetRenderDrawColor(g->renderer, c.r, c.g, c.b, 255);
                SDL_RenderDrawLine(g->renderer, x0 * px + px / 2, y0 * px + px / 2, x * px + px / 2, y * px + px / 2);
            }
        }
    }
    if (!e->g_active) return;
    if (gs == G_RECT) {
        int x0 = SDL_min(e->g_x0, e->g_x1), x1 = SDL_max(e->g_x0, e->g_x1);
        int y0 = SDL_min(e->g_y0, e->g_y1), y1 = SDL_max(e->g_y0, e->g_y1);
        gfx_fill(g, x0 * px, y0 * px, (x1 - x0 + 1) * px, (y1 - y0 + 1) * px, (SDL_Color){ 250, 200, 70, 50 });
        gfx_outline(g, x0 * px, y0 * px, (x1 - x0 + 1) * px, (y1 - y0 + 1) * px, c);
    } else if (gs == G_LINE || gs == G_CIRCLE) {
        SDL_SetRenderDrawColor(g->renderer, c.r, c.g, c.b, 255);
        SDL_RenderDrawLine(g->renderer, e->g_x0 * px + px / 2, e->g_y0 * px + px / 2, e->g_x1 * px + px / 2,
                           e->g_y1 * px + px / 2);
        if (gs == G_CIRCLE) {
            int dx = e->g_x1 - e->g_x0, dy = e->g_y1 - e->g_y0;
            float rr = SDL_sqrtf((float)(dx * dx + dy * dy));
            for (int i = 0; i < 64; i++) {
                float an = (float)i / 64 * 6.2831853f;
                gfx_fill(g, (int)((e->g_x0 + 0.5f + rr * SDL_cosf(an)) * px) - 1,
                         (int)((e->g_y0 + 0.5f + rr * SDL_sinf(an)) * px) - 1, 3, 3, c);
            }
        }
    }
}
