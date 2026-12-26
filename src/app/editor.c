/*
 * editor.c — level editor mode.
 *
 * The editor is only a UI: every modification is performed through the
 * region editing API (world/region_edit.h) or the command language
 * (world/edit_cmd.h) — the same tools a narrative director can call.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../core/util.h"
#include "../render/map_view.h"
#include "../world/edit_cmd.h"
#include "../world/region_doc.h"
#include "../world/region_edit.h"
#include "../world/registry.h"
#include "app.h"

/* ---- layout (logical pixels) ------------------------------------------ */
#define MAP_PX 16           /* editor shows the whole 50x50 region at 16px */
#define PANEL_X 800
#define PANEL_W (GFX_W - PANEL_X)
#define PAL_ICON 32
#define PAL_STEP 34
#define PAL_COLS 13
#define PAL_X (PANEL_X + 14)
#define PAL_TERRAIN_Y 56

static MapView editor_view(const App *a)
{
    MapView v = { 0 };
    v.view_w = REGION_W;
    v.view_h = REGION_H;
    v.tile_px = MAP_PX;
    v.ascii = a->ascii;
    v.show_spawn = true;
    v.grid = a->editor.show_grid;
    v.player_x = v.player_y = -1;
    return v;
}

void app_set_status(App *a, bool error, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->editor.status, sizeof a->editor.status, fmt, ap);
    va_end(ap);
    a->editor.status_is_error = error;
}

/* ---- palette ------------------------------------------------------------ */
static int palette_rows(int count) { return (count + PAL_COLS - 1) / PAL_COLS; }

static int entity_block_y(void)
{
    return PAL_TERRAIN_Y + palette_rows(TER_COUNT) * PAL_STEP + 26;
}

/* Screen rect of palette entry i. */
static void palette_rect(const Editor *e, int i, int *x, int *y)
{
    const PaletteEntry *p = &e->palette[i];
    int local = i, base_y = PAL_TERRAIN_Y;
    if (p->kind != PAL_TERRAIN) { local = i - TER_COUNT; base_y = entity_block_y(); }
    *x = PAL_X + (local % PAL_COLS) * PAL_STEP;
    *y = base_y + (local / PAL_COLS) * PAL_STEP;
}

static int palette_hit(const Editor *e, int mx, int my)
{
    for (int i = 0; i < e->n_palette; i++) {
        int x, y;
        palette_rect(e, i, &x, &y);
        if (mx >= x && my >= y && mx < x + PAL_ICON && my < y + PAL_ICON) return i;
    }
    return -1;
}

static void palette_sprite(const PaletteEntry *p, int *col, int *row)
{
    if (p->kind == PAL_TERRAIN) { *col = TERRAIN_DEFS[p->id].sheet_col; *row = TERRAIN_DEFS[p->id].sheet_row; }
    else if (p->kind == PAL_ENTITY) { *col = ENTITY_DEFS[p->id].sheet_col; *row = ENTITY_DEFS[p->id].sheet_row; }
    else { *col = 39; *row = 13; } /* an "X" box icon for the eraser */
}

static void palette_label(const PaletteEntry *p, char *out, size_t cap)
{
    if (p->kind == PAL_TERRAIN) {
        const TerrainDef *t = &TERRAIN_DEFS[p->id];
        snprintf(out, cap, "'%c' %s (terrain)", t->glyph, t->name);
    } else if (p->kind == PAL_ENTITY) {
        const EntityDef *d = &ENTITY_DEFS[p->id];
        if (p->id == ENT_PLAYER) snprintf(out, cap, "'@' Player spawn point");
        else snprintf(out, cap, "'%c' %s (%s: %s)", d->glyph, d->name, entity_class_name(d->cls), d->id);
    } else {
        snprintf(out, cap, "Eraser (removes entities)");
    }
}

static const char *palette_desc(const PaletteEntry *p)
{
    if (p->kind == PAL_TERRAIN) return TERRAIN_DEFS[p->id].desc;
    if (p->kind == PAL_ENTITY) return p->id == ENT_PLAYER ? "Where the player starts. Only one per region." : ENTITY_DEFS[p->id].desc;
    return "Left-click removes entities under the brush. Terrain is unchanged.";
}

/* ---- undo --------------------------------------------------------------- */
static void undo_push(App *a)
{
    Editor *e = &a->editor;
    int slot = e->undo_top;
    if (!e->undo[slot]) e->undo[slot] = malloc(sizeof(Region));
    if (!e->undo[slot]) return;
    memcpy(e->undo[slot], a->region, sizeof(Region));
    e->undo_top = (e->undo_top + 1) % UNDO_MAX;
    if (e->undo_count < UNDO_MAX) e->undo_count++;
}

static void undo_pop(App *a)
{
    Editor *e = &a->editor;
    if (e->undo_count == 0) { app_set_status(a, false, "Nothing to undo."); return; }
    e->undo_top = (e->undo_top + UNDO_MAX - 1) % UNDO_MAX;
    e->undo_count--;
    memcpy(a->region, e->undo[e->undo_top], sizeof(Region));
    e->dirty = true;
    app_set_status(a, false, "Undo (%d more available).", e->undo_count);
}

/* ---- painting ----------------------------------------------------------- */
static void apply_tool(App *a, int x0, int y0, int x1, int y1, bool flood)
{
    Editor *e = &a->editor;
    const PaletteEntry *p = &e->palette[e->selected];
    EditResult r = EDIT_OK;
    switch (p->kind) {
    case PAL_TERRAIN:
        r = flood ? edit_flood_fill(a->region, x1, y1, p->id)
                  : edit_brush_line(a->region, x0, y0, x1, y1, e->brush_radius, p->id);
        break;
    case PAL_ENTITY:
        if (e->last_x < 0) r = edit_place_entity(a->region, p->id, x1, y1, NULL); /* click only, no drag trail */
        break;
    case PAL_ERASER:
        r = edit_erase_entities(a->region, x1, y1, e->brush_radius);
        if (r == EDIT_ERR_NOT_FOUND) r = EDIT_OK;
        break;
    }
    if (r != EDIT_OK) app_set_status(a, true, "Edit failed: %s", edit_result_str(r));
    e->dirty = true;
}

static void eyedrop(App *a, int x, int y)
{
    Editor *e = &a->editor;
    int ent = region_entity_at(a->region, x, y);
    bool spawn = (x == a->region->spawn_x && y == a->region->spawn_y);
    for (int i = 0; i < e->n_palette; i++) {
        const PaletteEntry *p = &e->palette[i];
        bool match = spawn ? (p->kind == PAL_ENTITY && p->id == ENT_PLAYER)
                   : ent >= 0 ? (p->kind == PAL_ENTITY && p->id == a->region->entities[ent].type)
                   : (p->kind == PAL_TERRAIN && p->id == a->region->terrain[y][x]);
        if (match) { e->selected = i; break; }
    }
}

static bool save_region(App *a)
{
    char err[256];
    if (!region_doc_save(a->region, a->region_path, err, sizeof err)) {
        app_set_status(a, true, "Save failed: %s", err);
        return false;
    }
    a->editor.dirty = false;
    app_set_status(a, false, "Saved %s", a->region_path);
    return true;
}

/* ---- lifecycle ---------------------------------------------------------- */
void editor_init(App *a)
{
    Editor *e = &a->editor;
    memset(e, 0, sizeof *e);
    for (int i = 0; i < TER_COUNT; i++) e->palette[e->n_palette++] = (PaletteEntry){ PAL_TERRAIN, i };
    for (int i = 0; i < ENT_COUNT; i++) e->palette[e->n_palette++] = (PaletteEntry){ PAL_ENTITY, i };
    e->palette[e->n_palette++] = (PaletteEntry){ PAL_ERASER, 0 };
    e->selected = TER_TREE;
    e->hover_palette = -1;
    e->hover_x = e->hover_y = -1;
    e->last_x = e->last_y = -1;
    app_set_status(a, false, "Pick a tile on the right, paint on the map. Ctrl+S saves, P play-tests.");
}

void editor_free(App *a)
{
    for (int i = 0; i < UNDO_MAX; i++) free(a->editor.undo[i]);
    memset(a->editor.undo, 0, sizeof a->editor.undo);
}

/* ---- input -------------------------------------------------------------- */
static void console_submit(App *a)
{
    Editor *e = &a->editor;
    char *cmd = str_trim(e->console);
    if (*cmd) {
        undo_push(a);
        char err[256];
        if (edit_cmd_exec(a->region, cmd, err, sizeof err)) {
            e->dirty = true;
            app_set_status(a, false, "> %s", cmd);
        } else {
            undo_pop(a);
            app_set_status(a, true, "%s", err);
        }
    }
    e->console[0] = '\0';
    e->console_open = false;
    SDL_StopTextInput();
}

static void handle_console_key(App *a, const SDL_KeyboardEvent *k)
{
    Editor *e = &a->editor;
    switch (k->keysym.sym) {
    case SDLK_ESCAPE: e->console_open = false; e->console[0] = '\0'; SDL_StopTextInput(); break;
    case SDLK_RETURN: case SDLK_KP_ENTER: console_submit(a); break;
    case SDLK_BACKSPACE: {
        size_t n = strlen(e->console);
        if (n) e->console[n - 1] = '\0';
        break;
    }
    default: break;
    }
}

void editor_handle_event(App *a, const SDL_Event *ev)
{
    Editor *e = &a->editor;
    MapView v = editor_view(a);
    int tx, ty;

    switch (ev->type) {
    case SDL_TEXTINPUT:
        if (e->console_open) {
            size_t n = strlen(e->console), add = strlen(ev->text.text);
            if (n == 0 && (strcmp(ev->text.text, ":") == 0 || strcmp(ev->text.text, ";") == 0)) break; /* opening key */
            if (n + add < CONSOLE_CAP) memcpy(e->console + n, ev->text.text, add + 1);
        }
        break;

    case SDL_KEYDOWN: {
        if (e->console_open) { handle_console_key(a, &ev->key); break; }
        SDL_Keycode key = ev->key.keysym.sym;
        bool ctrl = (ev->key.keysym.mod & KMOD_CTRL) != 0;
        if (key != SDLK_ESCAPE) e->confirm_quit = false;
        if (ctrl && key == SDLK_s) save_region(a);
        else if (ctrl && key == SDLK_z) undo_pop(a);
        else if (key == SDLK_LEFTBRACKET) { if (e->brush_radius > 0) e->brush_radius--; }
        else if (key == SDLK_RIGHTBRACKET) { if (e->brush_radius < 8) e->brush_radius++; }
        else if (key == SDLK_g) e->show_grid = !e->show_grid;
        else if (key == SDLK_p || key == SDLK_F5) play_start(a);
        else if (key == SDLK_SEMICOLON || key == SDLK_RETURN) {
            e->console_open = true;
            e->console[0] = '\0';
            SDL_StartTextInput();
        } else if (key == SDLK_ESCAPE) {
            if (e->dirty && !e->confirm_quit) {
                e->confirm_quit = true;
                app_set_status(a, true, "Unsaved changes! Esc again to quit without saving, Ctrl+S to save.");
            } else {
                a->running = false;
            }
        }
        break;
    }

    case SDL_MOUSEMOTION:
        e->hover_palette = palette_hit(e, ev->motion.x, ev->motion.y);
        if (map_view_pick(&v, ev->motion.x, ev->motion.y, &tx, &ty)) {
            e->hover_x = tx; e->hover_y = ty;
            if (e->painting && (tx != e->last_x || ty != e->last_y)) {
                apply_tool(a, e->last_x, e->last_y, tx, ty, false);
                e->last_x = tx; e->last_y = ty;
            }
        } else {
            e->hover_x = e->hover_y = -1;
        }
        break;

    case SDL_MOUSEBUTTONDOWN: {
        int hit = palette_hit(e, ev->button.x, ev->button.y);
        if (hit >= 0) { e->selected = hit; break; }
        if (!map_view_pick(&v, ev->button.x, ev->button.y, &tx, &ty)) break;
        if (ev->button.button == SDL_BUTTON_RIGHT) { eyedrop(a, tx, ty); break; }
        if (ev->button.button != SDL_BUTTON_LEFT) break;
        undo_push(a); /* one undo step per stroke */
        bool flood = (SDL_GetModState() & KMOD_SHIFT) != 0;
        e->painting = !flood;
        e->last_x = -1;
        apply_tool(a, tx, ty, tx, ty, flood);
        e->last_x = tx; e->last_y = ty;
        break;
    }

    case SDL_MOUSEBUTTONUP:
        if (ev->button.button == SDL_BUTTON_LEFT) { e->painting = false; e->last_x = e->last_y = -1; }
        break;
    }
}

/* ---- drawing ------------------------------------------------------------ */
static void draw_palette(App *a)
{
    Editor *e = &a->editor;
    gfx_text(&a->gfx, PAL_X, PAL_TERRAIN_Y - 22, "TERRAIN", COL_DIM);
    gfx_text(&a->gfx, PAL_X, entity_block_y() - 22, "ENTITIES   (glyph = class)", COL_DIM);
    for (int i = 0; i < e->n_palette; i++) {
        int x, y, col, row;
        palette_rect(e, i, &x, &y);
        palette_sprite(&e->palette[i], &col, &row);
        gfx_fill(&a->gfx, x, y, PAL_ICON, PAL_ICON, COL_BG);
        if (a->ascii && e->palette[i].kind != PAL_ERASER) {
            char glyph = e->palette[i].kind == PAL_TERRAIN ? TERRAIN_DEFS[e->palette[i].id].glyph
                                                          : ENTITY_DEFS[e->palette[i].id].glyph;
            gfx_glyph(&a->gfx, glyph, x + 6, y, 20, 32, gfx_sprite_color(&a->gfx, col, row));
        } else {
            gfx_sprite(&a->gfx, col, row, x, y, PAL_ICON, 255);
        }
        if (i == e->selected) {
            gfx_outline(&a->gfx, x - 2, y - 2, PAL_ICON + 4, PAL_ICON + 4, COL_ACCENT);
            gfx_outline(&a->gfx, x - 1, y - 1, PAL_ICON + 2, PAL_ICON + 2, COL_ACCENT);
        } else if (i == e->hover_palette) {
            gfx_outline(&a->gfx, x - 1, y - 1, PAL_ICON + 2, PAL_ICON + 2, COL_TEXT);
        }
    }
}

static void draw_info(App *a, int y)
{
    Editor *e = &a->editor;
    Gfx *g = &a->gfx;
    char buf[512];
    const int x = PANEL_X + 14, w = PANEL_W - 28;

    int show = e->hover_palette >= 0 ? e->hover_palette : e->selected;
    palette_label(&e->palette[show], buf, sizeof buf);
    gfx_text(g, x, y, e->hover_palette >= 0 ? "Hover:" : "Brush:", COL_DIM);
    gfx_text(g, x + 70, y, buf, COL_ACCENT);
    y += FONT_H;
    y += gfx_text_wrap(g, x + 70, y, w - 70, palette_desc(&e->palette[show]), COL_TEXT);
    snprintf(buf, sizeof buf, "Brush size: %dx%d   ([ and ] to change)", e->brush_radius * 2 + 1, e->brush_radius * 2 + 1);
    gfx_text(g, x, y + 6, buf, COL_TEXT);
    y += FONT_H + 16;

    gfx_fill(g, x, y, w, 1, COL_DIM);
    y += 8;
    if (e->hover_x >= 0) {
        int t = a->region->terrain[e->hover_y][e->hover_x];
        snprintf(buf, sizeof buf, "Tile (%d,%d): '%c' %s", e->hover_x, e->hover_y, TERRAIN_DEFS[t].glyph, TERRAIN_DEFS[t].name);
        gfx_text(g, x, y, buf, COL_TEXT);
        y += FONT_H;
        int ent = region_entity_at(a->region, e->hover_x, e->hover_y);
        if (e->hover_x == a->region->spawn_x && e->hover_y == a->region->spawn_y) {
            gfx_text(g, x, y, "Player spawn point", COL_ACCENT);
            y += FONT_H;
        }
        if (ent >= 0) {
            const Entity *en = &a->region->entities[ent];
            snprintf(buf, sizeof buf, "Entity: '%c' %s", ENTITY_DEFS[en->type].glyph, ENTITY_DEFS[en->type].id);
            gfx_text(g, x, y, buf, COL_ACCENT);
            y += FONT_H;
            if (en->props[0]) y += gfx_text_wrap(g, x + 20, y, w - 20, en->props, COL_DIM);
        }
    } else {
        snprintf(buf, sizeof buf, "Region: %s  [%s]", a->region->name, a->region->biome);
        gfx_text(g, x, y, buf, COL_TEXT);
        y += FONT_H;
        snprintf(buf, sizeof buf, "Entities: %d/%d   Spawn: (%d,%d)", a->region->n_entities, REGION_MAX_ENTITIES,
                 a->region->spawn_x, a->region->spawn_y);
        gfx_text(g, x, y, buf, COL_DIM);
        y += FONT_H;
        if (!region_passable(a->region, a->region->spawn_x, a->region->spawn_y)) {
            gfx_text(g, x, y, "Warning: spawn is on a blocked tile!", COL_WARN);
            y += FONT_H;
        }
    }
}

static void draw_help(App *a)
{
    static const char *lines[] = {
        "L-click/drag paint   Shift+click flood fill",
        "R-click pick tile    Ctrl+Z undo   Ctrl+S save",
        "Tab ASCII view   G grid   F11 fullscreen",
        ": command line (e.g. prop 10 12 name \"Ada\")",
        "P play-test from spawn    Esc quit",
    };
    int y = GFX_H - 52 - (int)ARRAY_LEN(lines) * FONT_H;
    for (size_t i = 0; i < ARRAY_LEN(lines); i++, y += FONT_H) gfx_text(&a->gfx, PANEL_X + 14, y, lines[i], COL_DIM);
}

void editor_draw(App *a)
{
    Editor *e = &a->editor;
    Gfx *g = &a->gfx;
    MapView v = editor_view(a);
    map_view_draw(g, a->region, &v);

    /* brush footprint preview */
    if (e->hover_x >= 0) {
        const PaletteEntry *p = &e->palette[e->selected];
        int r = p->kind == PAL_ENTITY ? 0 : e->brush_radius;
        int x0 = SDL_max(0, e->hover_x - r), y0 = SDL_max(0, e->hover_y - r);
        int x1 = SDL_min(REGION_W - 1, e->hover_x + r), y1 = SDL_min(REGION_H - 1, e->hover_y + r);
        gfx_outline(g, x0 * MAP_PX, y0 * MAP_PX, (x1 - x0 + 1) * MAP_PX, (y1 - y0 + 1) * MAP_PX, COL_ACCENT);
    }

    gfx_fill(g, PANEL_X, 0, PANEL_W, GFX_H, COL_PANEL);
    char title[160];
    snprintf(title, sizeof title, "LEVEL EDITOR%s  %s", e->dirty ? " *" : "", a->ascii ? "[ASCII]" : "[TILES]");
    gfx_text(g, PANEL_X + 14, 8, title, COL_ACCENT);
    draw_palette(a);
    int info_y = entity_block_y() + palette_rows(ENT_COUNT + 1) * PAL_STEP + 8;
    draw_info(a, info_y);
    draw_help(a);

    /* status / console line */
    int sy = GFX_H - 44;
    gfx_fill(g, PANEL_X, sy - 4, PANEL_W, 48, (SDL_Color){ 20, 14, 20, 255 });
    if (e->console_open) {
        char line[CONSOLE_CAP + 8];
        snprintf(line, sizeof line, ": %s_", e->console);
        size_t n = strlen(line), max = (size_t)(PANEL_W - 28) / FONT_W;
        gfx_text(g, PANEL_X + 14, sy + 8, n > max ? line + (n - max) : line, COL_ACCENT);
    } else {
        gfx_text_wrap(g, PANEL_X + 14, sy, PANEL_W - 28, e->status, e->status_is_error ? COL_WARN : COL_TEXT);
    }
}
