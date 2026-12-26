#include "map_view.h"

#include "../world/registry.h"

static SDL_Color rgb(Rgba c) { return (SDL_Color){ c.r, c.g, c.b, 255 }; }

static SDL_Color mix(SDL_Color a, SDL_Color b, int pct_b)
{
    return (SDL_Color){ (Uint8)((a.r * (100 - pct_b) + b.r * pct_b) / 100),
                        (Uint8)((a.g * (100 - pct_b) + b.g * pct_b) / 100),
                        (Uint8)((a.b * (100 - pct_b) + b.b * pct_b) / 100), 255 };
}

static const SDL_Color WHITE = { 255, 255, 255, 255 };
static const SDL_Color ASCII_BG = { 18, 14, 18, 255 };

static void draw_cell_ascii(Gfx *g, char glyph, SDL_Color col, int x, int y, int px)
{
    /* font cell is 1:2; centre a glyph of height px in the square tile */
    int h = px, w = px / 2 + px / 8;
    gfx_glyph(g, glyph, x + (px - w) / 2, y, w, h, col);
}

/* Colour used for a terrain glyph in ASCII view. */
static SDL_Color terrain_ascii_color(Gfx *g, const TerrainDef *t)
{
    if (t->layer == LAYER_BASE) return mix(rgb(t->bg), WHITE, 12); /* base glyphs stay quiet */
    if (t->sheet_col < 0) return mix(rgb(t->bg), WHITE, 30);
    return gfx_sprite_color(g, t->sheet_col, t->sheet_row);
}

static void draw_terrain_cell(Gfx *g, const Region *r, const MapView *v, int rx, int ry, int sx, int sy, int layers)
{
    const int px = v->tile_px;
    const TerrainDef *b = &TERRAIN_DEFS[r->base[ry][rx]];
    int f = r->feature[ry][rx];
    const TerrainDef *ft = (layers & SHOW_FEATURES) && terrain_is_feature(f) ? &TERRAIN_DEFS[f] : NULL;
    bool base = (layers & SHOW_BASE) != 0;

    if (v->ascii) {
        /* background hints at the base even when a feature glyph covers it */
        gfx_fill(g, sx, sy, px, px, base ? mix(ASCII_BG, rgb(b->bg), 22) : ASCII_BG);
        if (ft) draw_cell_ascii(g, ft->glyph, terrain_ascii_color(g, ft), sx, sy, px);
        else if (base) draw_cell_ascii(g, b->glyph, terrain_ascii_color(g, b), sx, sy, px);
        return;
    }

    if (base) {
        gfx_fill(g, sx, sy, px, px, rgb(b->bg));
        if (b->sheet_col >= 0) gfx_sprite(g, b->sheet_col, b->sheet_row, sx, sy, px, 255);
    } else {
        gfx_fill(g, sx, sy, px, px, COL_BG);
    }
    if (ft) {
        if (ft->bg.a) gfx_fill(g, sx, sy, px, px, (SDL_Color){ ft->bg.r, ft->bg.g, ft->bg.b, ft->bg.a });
        if (ft->sheet_col >= 0) gfx_sprite(g, ft->sheet_col, ft->sheet_row, sx, sy, px, 255);
    }
}

void map_view_draw(Gfx *g, const Region *r, const MapView *v)
{
    const int px = v->tile_px;
    const int layers = v->layers ? v->layers : SHOW_ALL;
    for (int ty = 0; ty < v->view_h; ty++) {
        for (int tx = 0; tx < v->view_w; tx++) {
            int rx = v->view_x + tx, ry = v->view_y + ty;
            int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
            if (!region_in_bounds(rx, ry)) {
                gfx_fill(g, sx, sy, px, px, (SDL_Color){ 0, 0, 0, 255 });
                continue;
            }
            draw_terrain_cell(g, r, v, rx, ry, sx, sy, layers);
        }
    }

    /* entity layer: drawn over the base colour, hiding any feature sprite */
    if (layers & SHOW_ENTITIES) {
        for (int i = 0; i < r->n_entities; i++) {
            const Entity *e = &r->entities[i];
            int tx = e->x - v->view_x, ty = e->y - v->view_y;
            if (tx < 0 || ty < 0 || tx >= v->view_w || ty >= v->view_h) continue;
            const EntityDef *d = &ENTITY_DEFS[e->type];
            int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
            draw_terrain_cell(g, r, v, e->x, e->y, sx, sy, layers & SHOW_BASE);
            if (v->ascii) {
                gfx_fill(g, sx, sy, px, px, ASCII_BG);
                draw_cell_ascii(g, d->glyph, gfx_sprite_color(g, d->sheet_col, d->sheet_row), sx, sy, px);
            } else {
                gfx_sprite(g, d->sheet_col, d->sheet_row, sx, sy, px, 255);
            }
        }
    }

    const EntityDef *pd = &ENTITY_DEFS[ENT_PLAYER];
    int pxs[2] = { -1, -1 }, pys[2] = { -1, -1 };
    Uint8 alpha[2] = { 255, 255 };
    if (v->show_spawn) { pxs[0] = r->spawn_x; pys[0] = r->spawn_y; alpha[0] = 220; }
    if (v->player_x >= 0) { pxs[1] = v->player_x; pys[1] = v->player_y; }
    for (int k = 0; k < 2; k++) {
        if (pxs[k] < 0) continue;
        int tx = pxs[k] - v->view_x, ty = pys[k] - v->view_y;
        if (tx < 0 || ty < 0 || tx >= v->view_w || ty >= v->view_h) continue;
        int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
        draw_terrain_cell(g, r, v, pxs[k], pys[k], sx, sy, layers & SHOW_BASE);
        if (v->ascii) {
            gfx_fill(g, sx, sy, px, px, ASCII_BG);
            draw_cell_ascii(g, pd->glyph, (SDL_Color){ 255, 255, 255, alpha[k] }, sx, sy, px);
        } else {
            gfx_sprite(g, pd->sheet_col, pd->sheet_row, sx, sy, px, alpha[k]);
        }
    }

    if (v->grid) {
        SDL_Color gc = { 0, 0, 0, 40 };
        for (int tx = 0; tx <= v->view_w; tx++) gfx_fill(g, v->screen_x + tx * px, v->screen_y, 1, v->view_h * px, gc);
        for (int ty = 0; ty <= v->view_h; ty++) gfx_fill(g, v->screen_x, v->screen_y + ty * px, v->view_w * px, 1, gc);
    }
}

bool map_view_pick(const MapView *v, int sx, int sy, int *tx, int *ty)
{
    int lx = sx - v->screen_x, ly = sy - v->screen_y;
    if (lx < 0 || ly < 0) return false;
    int cx = lx / v->tile_px, cy = ly / v->tile_px;
    if (cx >= v->view_w || cy >= v->view_h) return false;
    *tx = v->view_x + cx;
    *ty = v->view_y + cy;
    return region_in_bounds(*tx, *ty);
}
