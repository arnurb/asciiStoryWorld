#include "gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const SDL_Color COL_BG     = { 71, 45, 60, 255 };
const SDL_Color COL_PANEL  = { 34, 24, 32, 255 };
const SDL_Color COL_TEXT   = { 230, 224, 210, 255 };
const SDL_Color COL_DIM    = { 140, 128, 136, 255 };
const SDL_Color COL_ACCENT = { 250, 200, 70, 255 };
const SDL_Color COL_WARN   = { 240, 110, 90, 255 };

static SDL_Surface *load_bmp_keyed(const char *dir, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    SDL_Surface *s = SDL_LoadBMP(path);
    if (!s) {
        fprintf(stderr, "gfx: cannot load %s: %s\n", path, SDL_GetError());
        return NULL;
    }
    SDL_Surface *conv = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(s);
    if (!conv) return NULL;
    /* magenta colour key -> transparent */
    SDL_LockSurface(conv);
    for (int y = 0; y < conv->h; y++) {
        Uint8 *row = (Uint8 *)conv->pixels + y * conv->pitch;
        for (int x = 0; x < conv->w; x++) {
            Uint8 *p = row + x * 4;
            if (p[0] == 255 && p[1] == 0 && p[2] == 255) p[3] = 0;
        }
    }
    SDL_UnlockSurface(conv);
    return conv;
}

static void compute_sprite_colors(Gfx *g, SDL_Surface *s)
{
    g->sheet_cols = s->w / SHEET_TILE;
    g->sheet_rows = s->h / SHEET_TILE;
    g->sprite_color = calloc((size_t)(g->sheet_cols * g->sheet_rows), sizeof(SDL_Color));
    if (!g->sprite_color) return;
    SDL_LockSurface(s);
    for (int r = 0; r < g->sheet_rows; r++)
        for (int c = 0; c < g->sheet_cols; c++) {
            long sum[3] = { 0, 0, 0 }, n = 0;
            for (int y = 0; y < SHEET_TILE; y++) {
                Uint8 *row = (Uint8 *)s->pixels + (r * SHEET_TILE + y) * s->pitch;
                for (int x = 0; x < SHEET_TILE; x++) {
                    Uint8 *p = row + (c * SHEET_TILE + x) * 4;
                    if (p[3] == 0) continue;
                    sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; n++;
                }
            }
            SDL_Color col = { 200, 200, 200, 255 };
            if (n) col = (SDL_Color){ (Uint8)(sum[0] / n), (Uint8)(sum[1] / n), (Uint8)(sum[2] / n), 255 };
            /* brighten dark colours so ASCII stays readable on the background */
            int lum = (col.r * 3 + col.g * 6 + col.b) / 10;
            if (lum < 110) {
                int boost = 110 - lum;
                col.r = (Uint8)SDL_min(255, col.r + boost);
                col.g = (Uint8)SDL_min(255, col.g + boost);
                col.b = (Uint8)SDL_min(255, col.b + boost);
            }
            g->sprite_color[r * g->sheet_cols + c] = col;
        }
    SDL_UnlockSurface(s);
}

bool gfx_init(Gfx *g, const char *title, const char *asset_dir)
{
    memset(g, 0, sizeof *g);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0"); /* crisp pixels */
    g->window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, GFX_W, GFX_H,
                                 SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g->window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }
    g->renderer = SDL_CreateRenderer(g->window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g->renderer) g->renderer = SDL_CreateRenderer(g->window, -1, SDL_RENDERER_SOFTWARE);
    if (!g->renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_RenderSetLogicalSize(g->renderer, GFX_W, GFX_H);
    SDL_SetRenderDrawBlendMode(g->renderer, SDL_BLENDMODE_BLEND);

    SDL_Surface *tiles = load_bmp_keyed(asset_dir, "tiles.bmp");
    SDL_Surface *font = load_bmp_keyed(asset_dir, "font.bmp");
    if (!tiles || !font) return false;
    compute_sprite_colors(g, tiles);
    g->tiles = SDL_CreateTextureFromSurface(g->renderer, tiles);
    SDL_LockSurface(tiles); /* turn the surface into a white silhouette mask */
    for (int y = 0; y < tiles->h; y++) {
        Uint8 *row = (Uint8 *)tiles->pixels + y * tiles->pitch;
        for (int x = 0; x < tiles->w; x++)
            if (row[x * 4 + 3]) row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 255;
    }
    SDL_UnlockSurface(tiles);
    g->tiles_mask = SDL_CreateTextureFromSurface(g->renderer, tiles);
    if (g->tiles_mask) SDL_SetTextureBlendMode(g->tiles_mask, SDL_BLENDMODE_BLEND);
    g->font = SDL_CreateTextureFromSurface(g->renderer, font);
    SDL_FreeSurface(tiles);
    SDL_FreeSurface(font);
    if (!g->tiles || !g->font) {
        fprintf(stderr, "texture creation failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetTextureBlendMode(g->tiles, SDL_BLENDMODE_BLEND);
    SDL_SetTextureBlendMode(g->font, SDL_BLENDMODE_BLEND);
    return true;
}

void gfx_shutdown(Gfx *g)
{
    if (g->tiles) SDL_DestroyTexture(g->tiles);
    if (g->tiles_mask) SDL_DestroyTexture(g->tiles_mask);
    if (g->font) SDL_DestroyTexture(g->font);
    if (g->renderer) SDL_DestroyRenderer(g->renderer);
    if (g->window) SDL_DestroyWindow(g->window);
    free(g->sprite_color);
    SDL_Quit();
    memset(g, 0, sizeof *g);
}

void gfx_toggle_fullscreen(Gfx *g)
{
    g->fullscreen = !g->fullscreen;
    SDL_SetWindowFullscreen(g->window, g->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

void gfx_clear(Gfx *g, SDL_Color c)
{
    SDL_SetRenderDrawColor(g->renderer, 0, 0, 0, 255); /* letterbox bars */
    SDL_RenderClear(g->renderer);
    gfx_fill(g, 0, 0, GFX_W, GFX_H, c);
}

void gfx_present(Gfx *g) { SDL_RenderPresent(g->renderer); }

void gfx_fill(Gfx *g, int x, int y, int w, int h, SDL_Color c)
{
    SDL_SetRenderDrawColor(g->renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = { x, y, w, h };
    SDL_RenderFillRect(g->renderer, &r);
}

void gfx_outline(Gfx *g, int x, int y, int w, int h, SDL_Color c)
{
    SDL_SetRenderDrawColor(g->renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = { x, y, w, h };
    SDL_RenderDrawRect(g->renderer, &r);
}

void gfx_sprite(Gfx *g, int col, int row, int x, int y, int size, Uint8 alpha)
{
    SDL_Rect src = { col * SHEET_TILE, row * SHEET_TILE, SHEET_TILE, SHEET_TILE };
    SDL_Rect dst = { x, y, size, size };
    SDL_SetTextureAlphaMod(g->tiles, alpha);
    SDL_RenderCopy(g->renderer, g->tiles, &src, &dst);
}

void gfx_sprite_tinted(Gfx *g, int col, int row, int x, int y, int size, SDL_Color c)
{
    if (!g->tiles_mask) { gfx_sprite(g, col, row, x, y, size, c.a); return; }
    SDL_Rect src = { col * SHEET_TILE, row * SHEET_TILE, SHEET_TILE, SHEET_TILE };
    SDL_Rect dst = { x, y, size, size };
    SDL_SetTextureColorMod(g->tiles_mask, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(g->tiles_mask, c.a);
    SDL_RenderCopy(g->renderer, g->tiles_mask, &src, &dst);
}

static const int OUTLINE_DIRS[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };

void gfx_sprite_outlined(Gfx *g, int col, int row, int x, int y, int size, Uint8 alpha)
{
    int o = size / SHEET_TILE > 0 ? size / SHEET_TILE : 1; /* one source pixel */
    SDL_SetTextureColorMod(g->tiles, 0, 0, 0);
    for (int i = 0; i < 8; i++) gfx_sprite(g, col, row, x + OUTLINE_DIRS[i][0] * o, y + OUTLINE_DIRS[i][1] * o, size, alpha);
    SDL_SetTextureColorMod(g->tiles, 255, 255, 255);
    gfx_sprite(g, col, row, x, y, size, alpha);
}

SDL_Color gfx_sprite_color(const Gfx *g, int col, int row)
{
    if (!g->sprite_color || col < 0 || row < 0 || col >= g->sheet_cols || row >= g->sheet_rows)
        return COL_TEXT;
    return g->sprite_color[row * g->sheet_cols + col];
}

void gfx_glyph(Gfx *g, char c, int x, int y, int w, int h, SDL_Color col)
{
    unsigned char uc = (unsigned char)c;
    if (uc < 32 || uc > 127) uc = '?';
    int i = uc - 32;
    SDL_Rect src = { (i % 16) * FONT_W, (i / 16) * FONT_H, FONT_W, FONT_H };
    SDL_Rect dst = { x, y, w, h };
    SDL_SetTextureColorMod(g->font, col.r, col.g, col.b);
    SDL_SetTextureAlphaMod(g->font, col.a);
    SDL_RenderCopy(g->renderer, g->font, &src, &dst);
}

void gfx_glyph_outlined(Gfx *g, char c, int x, int y, int w, int h, SDL_Color col)
{
    int o = h >= 24 ? 2 : 1;
    for (int i = 0; i < 8; i++)
        gfx_glyph(g, c, x + OUTLINE_DIRS[i][0] * o, y + OUTLINE_DIRS[i][1] * o, w, h, (SDL_Color){ 0, 0, 0, col.a });
    gfx_glyph(g, c, x, y, w, h, col);
}

int gfx_text(Gfx *g, int x, int y, const char *s, SDL_Color col)
{
    int cx = x;
    for (; *s && *s != '\n'; s++, cx += FONT_W) gfx_glyph(g, *s, cx, y, FONT_W, FONT_H, col);
    return cx - x;
}

int gfx_text_wrap(Gfx *g, int x, int y, int max_w, const char *s, SDL_Color col)
{
    int max_chars = max_w / FONT_W;
    if (max_chars < 1) max_chars = 1;
    int lines = 0;
    while (*s) {
        int len = (int)strcspn(s, "\n");
        int take = len;
        if (take > max_chars) {
            take = max_chars;
            while (take > 0 && s[take] != ' ') take--;
            if (take == 0) take = max_chars;
        }
        char buf[256];
        int n = take < (int)sizeof buf - 1 ? take : (int)sizeof buf - 1;
        memcpy(buf, s, (size_t)n);
        buf[n] = '\0';
        gfx_text(g, x, y + lines * FONT_H, buf, col);
        lines++;
        s += take;
        while (*s == ' ') s++;
        if (*s == '\n') s++;
    }
    return lines * FONT_H;
}
