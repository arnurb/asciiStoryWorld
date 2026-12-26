#include "map_view.h"

#include "../world/registry.h"

static void draw_cell_ascii(Gfx *g, char glyph, SDL_Color col, int x, int y, int px)
{
    /* font cell is 1:2; centre a glyph of height px in the square tile */
    int h = px, w = px / 2 + px / 8;
    gfx_glyph(g, glyph, x + (px - w) / 2, y, w, h, col);
}

void map_view_draw(Gfx *g, const Region *r, const MapView *v)
{
    const int px = v->tile_px;
    for (int ty = 0; ty < v->view_h; ty++) {
        for (int tx = 0; tx < v->view_w; tx++) {
            int rx = v->view_x + tx, ry = v->view_y + ty;
            int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
            if (!region_in_bounds(rx, ry)) {
                gfx_fill(g, sx, sy, px, px, (SDL_Color){ 0, 0, 0, 255 });
                continue;
            }
            const TerrainDef *t = &TERRAIN_DEFS[r->terrain[ry][rx]];
            gfx_fill(g, sx, sy, px, px, COL_BG);
            if (v->ascii) draw_cell_ascii(g, t->glyph, gfx_sprite_color(g, t->sheet_col, t->sheet_row), sx, sy, px);
            else gfx_sprite(g, t->sheet_col, t->sheet_row, sx, sy, px, 255);
        }
    }

    /* entity layer */
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        int tx = e->x - v->view_x, ty = e->y - v->view_y;
        if (tx < 0 || ty < 0 || tx >= v->view_w || ty >= v->view_h) continue;
        const EntityDef *d = &ENTITY_DEFS[e->type];
        int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
        gfx_fill(g, sx, sy, px, px, COL_BG); /* entity hides terrain sprite for legibility */
        if (v->ascii) draw_cell_ascii(g, d->glyph, gfx_sprite_color(g, d->sheet_col, d->sheet_row), sx, sy, px);
        else gfx_sprite(g, d->sheet_col, d->sheet_row, sx, sy, px, 255);
    }

    const EntityDef *pd = &ENTITY_DEFS[ENT_PLAYER];
    int pxs[2] = { -1, -1 }, pys[2] = { -1, -1 };
    Uint8 alpha[2] = { 255, 255 };
    if (v->show_spawn) { pxs[0] = r->spawn_x; pys[0] = r->spawn_y; alpha[0] = 200; }
    if (v->player_x >= 0) { pxs[1] = v->player_x; pys[1] = v->player_y; }
    for (int k = 0; k < 2; k++) {
        if (pxs[k] < 0) continue;
        int tx = pxs[k] - v->view_x, ty = pys[k] - v->view_y;
        if (tx < 0 || ty < 0 || tx >= v->view_w || ty >= v->view_h) continue;
        int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
        gfx_fill(g, sx, sy, px, px, COL_BG);
        if (v->ascii) draw_cell_ascii(g, pd->glyph, (SDL_Color){ 255, 255, 255, alpha[k] }, sx, sy, px);
        else gfx_sprite(g, pd->sheet_col, pd->sheet_row, sx, sy, px, alpha[k]);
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
