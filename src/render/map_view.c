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

static void draw_cell_ascii_outlined(Gfx *g, char glyph, SDL_Color col, int x, int y, int px)
{
    int h = px, w = px / 2 + px / 8;
    gfx_glyph_outlined(g, glyph, x + (px - w) / 2, y, w, h, col);
}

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
    if (t->layer == LAYER_COVER) return mix(rgb(t->bg), WHITE, 35);
    if (t->spr.sheet < 0) return mix(rgb(t->bg), WHITE, 30);
    return gfx_sprite_color(g, t->spr);
}

/* Slight per-tile colour variation so large areas don't look stamped. */
static SDL_Color jitter(int x, int y, int layer)
{
    unsigned h = tile_hash(x, y, 7u + (unsigned)layer);
    int base = 236 + (int)(h % 20u);              /* overall brightness 236..255 */
    int dr = (int)((h >> 8) % 9u) - 4, dg = (int)((h >> 12) % 9u) - 4, db = (int)((h >> 16) % 9u) - 4;
    return (SDL_Color){ (Uint8)SDL_clamp(base + dr, 0, 255), (Uint8)SDL_clamp(base + dg, 0, 255),
                        (Uint8)SDL_clamp(base + db, 0, 255), 255 };
}

/* Density level 0..3 for a T_DENSE cover: thin at its edges, full inside.
 * Off-map neighbours count as the same cover so map borders aren't thin. */
static int dense_level(const Region *r, int x, int y, int c)
{
    int n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            int nx = x + dx, ny = y + dy;
            if (!region_in_bounds(nx, ny) || r->cover[ny][nx] == c) n++;
        }
    return n >= 8 ? 3 : n >= 6 ? 2 : n >= 3 ? 1 : 0;
}

static void draw_layer_tile(Gfx *g, const Region *r, int t, int rx, int ry, int sx, int sy, int px, bool sprite)
{
    const TerrainDef *d = &TERRAIN_DEFS[t];
    if (!sprite || d->spr.sheet < 0) {
        if (d->layer == LAYER_BASE || d->bg.a) gfx_fill(g, sx, sy, px, px, rgb(d->bg));
        return;
    }
    Spr sp = terrain_sprite_at(t, rx, ry);
    if (d->flags & T_DENSE)
        sp.col = (short)(d->spr.col + dense_level(r, rx, ry, t) + ((tile_hash(rx, ry, 99u) & 1u) ? 4 : 0));
    gfx_sprite_mod(g, sp, sx, sy, px, jitter(rx, ry, d->layer));
}

/* Draw the terrain stack of one tile. `layers` selects visible layers;
 * under_entity (ASCII mode only): just the background, for an entity glyph. */
static void draw_terrain_cell(Gfx *g, const Region *r, const MapView *v, int rx, int ry, int sx, int sy, int layers,
                              bool under_entity)
{
    const int px = v->tile_px;
    const TerrainDef *b = (layers & SHOW_BASE) ? &TERRAIN_DEFS[r->base[ry][rx]] : NULL;
    int c = r->cover[ry][rx], f = r->feature[ry][rx];
    const TerrainDef *ct = (layers & SHOW_COVER) && terrain_is_cover(c) ? &TERRAIN_DEFS[c] : NULL;
    const TerrainDef *ft = (layers & SHOW_FEATURES) && terrain_is_feature(f) ? &TERRAIN_DEFS[f] : NULL;

    if (v->ascii) {
        /* background tinted by the surface (opaque floors, else the base); glyph of the top-most layer */
        const TerrainDef *surf = ct && ct->bg.a ? ct : b;
        gfx_fill(g, sx, sy, px, px, surf ? mix(ASCII_BG, rgb(surf->bg), 22) : ASCII_BG);
        if (under_entity) return;
        const TerrainDef *top = ft ? ft : ct ? ct : b;
        if (top) draw_cell_ascii(g, top->glyph, terrain_ascii_color(g, top), sx, sy, px);
        return;
    }
    gfx_fill(g, sx, sy, px, px, COL_BG);
    if (b) draw_layer_tile(g, r, r->base[ry][rx], rx, ry, sx, sy, px, true);
    if (ct) draw_layer_tile(g, r, c, rx, ry, sx, sy, px, true);
    if (ft) draw_layer_tile(g, r, f, rx, ry, sx, sy, px, !under_entity);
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
            draw_terrain_cell(g, r, v, rx, ry, sx, sy, layers, false);
        }
    }

    /* entity layer: in tile mode drawn (outlined) on top of the full terrain
     * stack, so bridges, crops, doors and trees stay visible under it; in
     * ASCII mode the entity's glyph replaces the terrain glyph */
    if (layers & SHOW_ENTITIES) {
        for (int i = 0; i < r->n_entities; i++) {
            const Entity *e = &r->entities[i];
            int tx = e->x - v->view_x, ty = e->y - v->view_y;
            if (tx < 0 || ty < 0 || tx >= v->view_w || ty >= v->view_h) continue;
            const EntityDef *d = &ENTITY_DEFS[e->type];
            int sx = v->screen_x + tx * px, sy = v->screen_y + ty * px;
            if (v->ascii) draw_terrain_cell(g, r, v, e->x, e->y, sx, sy, layers, true); /* one glyph per cell */
            if (v->ascii) draw_cell_ascii_outlined(g, d->glyph, gfx_sprite_color(g, d->spr), sx, sy, px);
            else gfx_sprite_outlined(g, entity_sprite_at(e->type, e->x, e->y), sx, sy, px, 255);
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
        if (v->ascii) draw_terrain_cell(g, r, v, pxs[k], pys[k], sx, sy, layers, true);
        if (v->ascii) draw_cell_ascii_outlined(g, pd->glyph, (SDL_Color){ 255, 255, 255, alpha[k] }, sx, sy, px);
        else gfx_sprite_outlined(g, pd->spr, sx, sy, px, alpha[k]);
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
