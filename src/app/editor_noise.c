/*
 * editor_noise.c — the editor's noise panel (key N): Base / Cover / Feature
 * tabs that re-roll a layer from Perlin noise bands, and a Creatures tab that
 * spawns wildlife by trophic level. Every change runs as an edit command
 * (shown in the panel), the same call a generator would make.
 */
#include <stdio.h>
#include <string.h>

#include "../cmd/edit_cmd.h"
#include "../core/noise.h"
#include "../core/util.h"
#include "../render/map_view.h"
#include "../world/ecology.h"
#include "../world/registry.h"
#include "app.h"

#define PANEL_X 800
#define PX0 (PANEL_X + 14)
#define PANEL_W (GFX_W - PANEL_X)

/* ---- noise tools -------------------------------------------------------- */
void editor_noise_init(NoiseUI *u, TerrainLayer layer)
{
    NoiseParams def;
    noise_params_default(&def, layer);
    memset(u, 0, sizeof *u);
    u->p = def;
    u->p.seed = 1 + (SDL_GetTicks() % 99991u) + 7u * (unsigned)layer;
    for (int i = 0; i < def.n_bands; i++) { u->ids[u->n] = def.bands[i].terrain; u->weight[u->n++] = def.bands[i].weight; }
    if (layer != LAYER_BASE) { /* make sure "(empty)" is listed */
        bool has_none = false;
        for (int i = 0; i < u->n; i++) has_none |= u->ids[i] == TERRAIN_NONE;
        if (!has_none) { u->ids[u->n] = TERRAIN_NONE; u->weight[u->n++] = 0; }
    }
    for (int t = 0; t < TER_COUNT && u->n < NOISE_UI_ROWS; t++) { /* remaining candidates, weight 0 */
        if (terrain_layer(t) != (int)layer) continue;
        if (layer != LAYER_BASE && !(TERRAIN_DEFS[t].flags & T_SCATTER)) continue;
        bool listed = false;
        for (int i = 0; i < u->n; i++) listed |= u->ids[i] == t;
        if (!listed) { u->ids[u->n] = t; u->weight[u->n++] = 0; }
    }
}

/* Rebuild the command from the panel state and run it through the command
 * language (the exact tool call a director would issue for the same result). */
static void noise_apply(App *a)
{
    Editor *e = &a->editor;
    int layer = e->noise_tab;
    NoiseUI *u = &e->noise_ui[layer];
    static const char *CMD[LAYER_TERRAIN_COUNT] = { "noise", "cover_noise", "feature_noise" };
    int n = snprintf(u->cmd, sizeof u->cmd, "%s %u %g", CMD[layer], (unsigned)u->p.seed, u->p.scale);
    int bands = 0;
    for (int i = 0; i < u->n && n < (int)sizeof u->cmd; i++) {
        if (u->weight[i] <= 0) continue;
        const char *id = u->ids[i] == TERRAIN_NONE ? "none" : TERRAIN_DEFS[u->ids[i]].id;
        n += snprintf(u->cmd + n, sizeof u->cmd - (size_t)n, " %s:%g", id, u->weight[i]);
        bands++;
    }
    if (n < (int)sizeof u->cmd) snprintf(u->cmd + n, sizeof u->cmd - (size_t)n, " octaves=%d", u->p.octaves);
    if (bands == 0) { app_set_status(a, true, "Noise: give at least one row a weight > 0."); return; }

    if (!e->noise_snapshotted) { editor_undo_push(a); e->noise_snapshotted = true; }
    char err[256];
    if (!edit_cmd_exec(a->region, u->cmd, err, sizeof err)) { app_set_status(a, true, "%s", err); return; }
    e->dirty = true;
    e->layers |= show_bit_for_layer(layer);
    app_set_status(a, false, "> %s", u->cmd);
}

/* Compact list of the glyphs of what a cover/feature may sit on. */
static void allowed_glyphs(int t, char *out, size_t cap)
{
    if (t == TERRAIN_NONE) { snprintf(out, cap, "any"); return; }
    size_t n = 0;
    for (int b = 0; b < TER_COVER_END && n + 1 < cap; b++)
        if (TERRAIN_DEFS[t].allowed & (1u << b)) out[n++] = TERRAIN_DEFS[b].glyph;
    out[n] = '\0';
}

/* Tab row shared by the terrain-noise tabs and the creatures tab. */
static int draw_noise_tabs(App *a, int y)
{
    Editor *e = &a->editor;
    static const char *TABS[LAYER_TERRAIN_COUNT + 1] = { "Base", "Cover", "Feature", "Creatures" };
    static const int W[LAYER_TERRAIN_COUNT + 1] = { 76, 86, 100, 114 };
    int x = PX0;
    for (int t = 0; t <= LAYER_TERRAIN_COUNT; t++) {
        if (editor_ui_button(a, x, y, W[t], 22, TABS[t], e->noise_tab == t)) { e->noise_tab = t; e->noise_snapshotted = false; }
        x += W[t] + 6;
    }
    return y + 26;
}

static void populate_apply(App *a)
{
    Editor *e = &a->editor;
    int n = snprintf(e->pop_cmd, sizeof e->pop_cmd, "populate %u density=%g", (unsigned)e->pop.seed, e->pop.density);
    uint32_t all = SPAWN_RULE_COUNT >= 32 ? 0xFFFFFFFFu : ((1u << SPAWN_RULE_COUNT) - 1u);
    if ((e->pop.enabled & all) != all) {
        n += snprintf(e->pop_cmd + n, sizeof e->pop_cmd - (size_t)n, " only=");
        bool first = true;
        for (int i = 0; i < SPAWN_RULE_COUNT; i++)
            if (e->pop.enabled & (1u << i)) {
                n += snprintf(e->pop_cmd + n, sizeof e->pop_cmd - (size_t)n, "%s%s", first ? "" : ",",
                              ENTITY_DEFS[SPAWN_RULES[i].entity].id);
                first = false;
            }
        if (first) { app_set_status(a, true, "Populate: enable at least one creature."); return; }
    }
    if (e->pop.keep && n < (int)sizeof e->pop_cmd) snprintf(e->pop_cmd + n, sizeof e->pop_cmd - (size_t)n, " keep");
    if (!e->noise_snapshotted) { editor_undo_push(a); e->noise_snapshotted = true; }
    char err[256];
    if (!edit_cmd_exec(a->region, e->pop_cmd, err, sizeof err)) { app_set_status(a, true, "%s", err); return; }
    e->dirty = true;
    e->layers |= SHOW_ENTITIES;
    app_set_status(a, false, "> %s", e->pop_cmd);
}

static void draw_creature_panel(App *a, int y)
{
    Editor *e = &a->editor;
    Gfx *g = &a->gfx;
    char buf[160];
    bool changed = false;
    y = draw_noise_tabs(a, y);
    gfx_text(g, PX0, y, "Lowest trophic level first, then predators.", COL_DIM);
    y += FONT_H + 2;
    for (int i = 0; i < SPAWN_RULE_COUNT; i++) {
        const SpawnRule *r = &SPAWN_RULES[i];
        const EntityDef *d = &ENTITY_DEFS[r->entity];
        bool on = (e->pop.enabled >> i) & 1u;
        int count = 0;
        for (int k = 0; k < a->region->n_entities; k++) count += a->region->entities[k].type == r->entity;
        PaletteEntry pe = { PAL_ENTITY, r->entity };
        editor_draw_palette_icon(a, &pe, PX0, y + 1, 18);
        snprintf(buf, sizeof buf, "L%d %s", r->level, d->name);
        gfx_text(g, PX0 + 26, y, buf, on ? COL_TEXT : COL_DIM);
        snprintf(buf, sizeof buf, "x%d", count);
        gfx_text(g, PX0 + 210, y, buf, count ? COL_ACCENT : COL_DIM);
        if (editor_ui_button(a, PX0 + 260, y, 52, 18, on ? "on" : "off", on)) { e->pop.enabled ^= 1u << i; changed = true; }
        snprintf(buf, sizeof buf, "r%d: %s", r->radius, r->requires);
        if (strlen(buf) > 44) strcpy(buf + 41, "...");
        gfx_text(g, PX0 + 26, y + 18, buf, COL_DIM);
        y += 40;
    }
    y += 2;
    snprintf(buf, sizeof buf, "Seed %u", (unsigned)e->pop.seed);
    gfx_text(g, PX0, y + 2, buf, COL_TEXT);
    if (editor_ui_button(a, PX0 + 150, y, 100, 22, "New seed", false)) {
        uint32_t st = e->pop.seed ^ SDL_GetTicks();
        e->pop.seed = rng_next(&st) % 1000000u;
        changed = true;
    }
    if (editor_ui_button(a, PX0 + 262, y, 90, 22, "Populate", false)) changed = true;
    if (editor_ui_button(a, PX0 + 358, y, 60, 22, "Close", false)) e->noise_open = false;
    y += 28;
    snprintf(buf, sizeof buf, "Density %.2g", e->pop.density);
    gfx_text(g, PX0, y + 2, buf, COL_TEXT);
    if (editor_ui_button(a, PX0 + 150, y, 22, 22, "-", false) && e->pop.density > 0.25f) { e->pop.density -= 0.25f; changed = true; }
    if (editor_ui_button(a, PX0 + 176, y, 22, 22, "+", false) && e->pop.density < 4.0f) { e->pop.density += 0.25f; changed = true; }
    if (editor_ui_button(a, PX0 + 228, y, 150, 22, e->pop.keep ? "keep existing" : "re-roll all", e->pop.keep)) {
        e->pop.keep = !e->pop.keep;
    }
    if (changed) populate_apply(a);
}

static void draw_terrain_noise_panel(App *a, int y)
{
    Editor *e = &a->editor;
    Gfx *g = &a->gfx;
    int layer = e->noise_tab;
    NoiseUI *u = &e->noise_ui[layer];
    char buf[64];
    bool changed = false;
    const int row_h = 20;

    y = draw_noise_tabs(a, y);
    static const char *HELP[LAYER_TERRAIN_COUNT] = {
        "Repaints all ground. Weight = share of the map. Order = low to high.",
        "Lies on allowed bases only. Weight = share of each base. Unlisted covers kept.",
        "Stands on allowed surfaces only. Weight = share of each surface. Unlisted kept.",
    };
    gfx_text_wrap(g, PX0, y, PANEL_W - 28, HELP[layer], COL_DIM);
    y += 2 * FONT_H + 2;
    gfx_text(g, PX0 + 150, y, "weight", COL_DIM);
    gfx_text(g, PX0 + 236, y, layer == LAYER_BASE ? "share" : "allowed on", COL_DIM);
    gfx_text(g, PX0 + 360, y, "order", COL_DIM);
    y += FONT_H;

    float total = 0;
    for (int i = 0; i < u->n; i++) total += u->weight[i];
    for (int i = 0; i < u->n; i++) {
        int t = u->ids[i];
        bool used = u->weight[i] > 0;
        if (t == TERRAIN_NONE) {
            gfx_fill(g, PX0, y + 1, 18, 18, COL_BG);
            gfx_text(g, PX0 + 26, y, "(empty)", used ? COL_TEXT : COL_DIM);
        } else {
            PaletteEntry pe = { PAL_TERRAIN, t };
            editor_draw_palette_icon(a, &pe, PX0, y + 1, 18);
            gfx_text(g, PX0 + 26, y, TERRAIN_DEFS[t].name, used ? COL_TEXT : COL_DIM);
        }
        if (editor_ui_button(a, PX0 + 150, y, 20, 18, "-", false) && u->weight[i] > 0) { u->weight[i] -= 1; changed = true; }
        snprintf(buf, sizeof buf, "%2g", u->weight[i]);
        gfx_text(g, PX0 + 176, y, buf, used ? COL_ACCENT : COL_DIM);
        if (editor_ui_button(a, PX0 + 202, y, 20, 18, "+", false) && u->weight[i] < 20) { u->weight[i] += 1; changed = true; }
        if (layer != LAYER_BASE) {
            allowed_glyphs(t, buf, sizeof buf);
            gfx_text(g, PX0 + 236, y, buf, COL_DIM);
        } else if (used && total > 0) {
            snprintf(buf, sizeof buf, "%3.0f%%", 100.0 * u->weight[i] / total);
            gfx_text(g, PX0 + 236, y, buf, COL_DIM);
        }
        int swap = -1;
        if (editor_ui_button(a, PX0 + 360, y, 24, 18, "^", false) && i > 0) swap = i - 1;
        if (editor_ui_button(a, PX0 + 388, y, 24, 18, "v", false) && i < u->n - 1) swap = i + 1;
        if (swap >= 0) {
            int ti = u->ids[i]; u->ids[i] = u->ids[swap]; u->ids[swap] = ti;
            float tw = u->weight[i]; u->weight[i] = u->weight[swap]; u->weight[swap] = tw;
            changed = true;
        }
        y += row_h;
    }
    y += 6;

    snprintf(buf, sizeof buf, "Seed %u", (unsigned)u->p.seed);
    gfx_text(g, PX0, y + 2, buf, COL_TEXT);
    if (editor_ui_button(a, PX0 + 150, y, 100, 22, "New seed", false)) {
        uint32_t st = u->p.seed ^ SDL_GetTicks();
        u->p.seed = rng_next(&st) % 1000000u;
        changed = true;
    }
    if (editor_ui_button(a, PX0 + 262, y, 70, 22, "Apply", false)) changed = true;
    if (editor_ui_button(a, PX0 + 342, y, 70, 22, "Close", false)) e->noise_open = false;
    y += 28;
    snprintf(buf, sizeof buf, "Blob size %g", u->p.scale);
    gfx_text(g, PX0, y + 2, buf, COL_TEXT);
    if (editor_ui_button(a, PX0 + 150, y, 22, 22, "-", false) && u->p.scale > 2) { u->p.scale -= 2; changed = true; }
    if (editor_ui_button(a, PX0 + 176, y, 22, 22, "+", false) && u->p.scale < 60) { u->p.scale += 2; changed = true; }
    snprintf(buf, sizeof buf, "Detail %d", u->p.octaves);
    gfx_text(g, PX0 + 228, y + 2, buf, COL_TEXT);
    if (editor_ui_button(a, PX0 + 320, y, 22, 22, "-", false) && u->p.octaves > 1) { u->p.octaves--; changed = true; }
    if (editor_ui_button(a, PX0 + 346, y, 22, 22, "+", false) && u->p.octaves < 8) { u->p.octaves++; changed = true; }

    if (changed) noise_apply(a);
}

void editor_noise_draw(App *a, int y)
{
    if (a->editor.noise_tab == LAYER_TERRAIN_COUNT) draw_creature_panel(a, y);
    else draw_terrain_noise_panel(a, y);
}

/* ---- lifecycle ---------------------------------------------------------- */
