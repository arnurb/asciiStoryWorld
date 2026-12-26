/*
 * app.h — top-level application state and mode switching.
 *
 * Modes:  EDITOR (paint the region)  <->  PLAY (walk it as the player).
 * Play mode always runs on a scratch copy, so testing never alters the
 * region being edited.
 */
#ifndef APP_APP_H
#define APP_APP_H

#include <stdbool.h>

#include "../render/gfx.h"
#include "../world/region.h"

#define UNDO_MAX 64
#define CONSOLE_CAP 512

typedef enum { MODE_EDITOR, MODE_PLAY } AppMode;

typedef enum { PAL_TERRAIN, PAL_ENTITY, PAL_ERASER } PaletteKind;
typedef struct { PaletteKind kind; int id; } PaletteEntry;

typedef struct {
    PaletteEntry palette[128];
    int n_palette;
    int selected;          /* palette index */
    int hover_palette;     /* -1 when none */
    int brush_radius;      /* 0 = single tile */
    bool painting;
    int last_x, last_y;    /* last painted tile during a drag */
    int hover_x, hover_y;  /* -1 when not over map */
    bool show_grid;

    Region *undo[UNDO_MAX]; /* ring of snapshots, oldest overwritten */
    int undo_top, undo_count;

    bool console_open;     /* ':' command line using the edit command language */
    char console[CONSOLE_CAP];

    bool dirty;
    bool confirm_quit;
    char status[256];
    bool status_is_error;
} Editor;

typedef struct {
    Region *world;         /* scratch copy of the edited region */
    int px, py;
    int turn;
    char message[256];
} Play;

typedef struct {
    Gfx gfx;
    AppMode mode;
    bool running;
    bool ascii;            /* Tab: raw ASCII view (what an LLM sees) */
    char region_path[512];
    Region *region;        /* the region being edited (authoritative) */
    Editor editor;
    Play play;
} App;

void app_set_status(App *a, bool error, const char *fmt, ...);

void editor_init(App *a);
void editor_free(App *a);
void editor_handle_event(App *a, const SDL_Event *ev);
void editor_draw(App *a);

void play_start(App *a);
void play_free(App *a);
void play_handle_event(App *a, const SDL_Event *ev);
void play_draw(App *a);

#endif
