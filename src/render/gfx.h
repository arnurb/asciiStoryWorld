/*
 * gfx.h — thin SDL2 wrapper: window, tile sheet, bitmap font, primitives.
 *
 * Everything draws in a fixed LOGICAL resolution (GFX_W x GFX_H); SDL scales
 * it to the actual window, so fullscreen / resizing just works and mouse
 * coordinates arrive in logical pixels.
 */
#ifndef RENDER_GFX_H
#define RENDER_GFX_H

#include <stdbool.h>
#include <SDL.h>

#include "../world/registry.h" /* Spr */

#define GFX_W 1280
#define GFX_H 800
#define SHEET_TILE 16

typedef struct {
    SDL_Texture *tex;
    SDL_Texture *mask;  /* every opaque pixel white: tinted silhouettes, outlines */
    int cols, rows;
    SDL_Color *avg;     /* average colour per cell (ASCII view) */
} GfxSheet;

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    GfxSheet sheets[SHEET_COUNT];
    SDL_Texture *font;
    bool fullscreen;
} Gfx;

extern const SDL_Color COL_BG;      /* tileset background (Kenney maroon) */
extern const SDL_Color COL_PANEL;
extern const SDL_Color COL_TEXT;
extern const SDL_Color COL_DIM;
extern const SDL_Color COL_ACCENT;
extern const SDL_Color COL_WARN;

bool gfx_init(Gfx *g, const char *title, const char *asset_dir);
void gfx_shutdown(Gfx *g);
void gfx_toggle_fullscreen(Gfx *g);

void gfx_clear(Gfx *g, SDL_Color c);
void gfx_present(Gfx *g);
void gfx_fill(Gfx *g, int x, int y, int w, int h, SDL_Color c);
void gfx_outline(Gfx *g, int x, int y, int w, int h, SDL_Color c);

/* Draw a sprite into a size x size square. alpha 0..255. */
void gfx_sprite(Gfx *g, Spr sp, int x, int y, int size, Uint8 alpha);
/* Same with a colour modulation (multiplies the sprite; used for per-tile hue jitter). */
void gfx_sprite_mod(Gfx *g, Spr sp, int x, int y, int size, SDL_Color mod);
/* Draw only the sprite's shape, filled with colour c (transparent elsewhere). */
void gfx_sprite_tinted(Gfx *g, Spr sp, int x, int y, int size, SDL_Color c);
/* Same as gfx_sprite, with a black outline (1 source pixel wide). */
void gfx_sprite_outlined(Gfx *g, Spr sp, int x, int y, int size, Uint8 alpha);
SDL_Color gfx_sprite_color(const Gfx *g, Spr sp);

/* Bitmap font. Glyph cell is FONT_W x FONT_H at scale 1. */
#define FONT_W 10
#define FONT_H 20
void gfx_glyph(Gfx *g, char c, int x, int y, int w, int h, SDL_Color col);
void gfx_glyph_outlined(Gfx *g, char c, int x, int y, int w, int h, SDL_Color col);
/* Draws text; returns width in pixels. Stops at '\n'. */
int gfx_text(Gfx *g, int x, int y, const char *s, SDL_Color col);
/* Word-wrapped text within max_w; returns height used. */
int gfx_text_wrap(Gfx *g, int x, int y, int max_w, const char *s, SDL_Color col);

#endif
