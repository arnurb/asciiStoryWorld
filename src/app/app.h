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
#include "../world/ecology.h"
#include "../world/region_edit.h"
#include "../world/registry.h"

#define UNDO_MAX 64
#define CONSOLE_CAP 512

typedef enum { MODE_EDITOR, MODE_PLAY } AppMode;

typedef enum { PAL_TERRAIN, PAL_ENTITY, PAL_ERASER, PAL_SELECT } PaletteKind;
typedef struct { PaletteKind kind; int id; } PaletteEntry;

/* Editable band list for a noise tool. Rows are in band order (low -> high). */
#define NOISE_UI_ROWS 48
typedef struct {
    int n;
    int ids[NOISE_UI_ROWS];       /* terrain id, or TERRAIN_NONE for "leave empty" */
    float weight[NOISE_UI_ROWS];
    NoiseParams p;                /* seed / scale / octaves (bands rebuilt on apply) */
    char cmd[768];                /* equivalent edit command (shown + logged) */
} NoiseUI;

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
    int layers;            /* SHOW_* mask of visible layers */

    /* immediate-mode panel widgets: a click waiting to be claimed by a button */
    bool click_pending;
    int click_x, click_y;
    int mouse_x, mouse_y;

    unsigned erase_mask;   /* ERASE_* layers the eraser clears */

    /* rectangle selection (select tool); persists while other tools are used */
    bool has_sel, sel_dragging;
    int sel_x0, sel_y0, sel_x1, sel_y1;
    int sel_from;          /* TERRAIN_ANY, TERRAIN_NONE or a type: what "Apply" replaces */
    int last_brush;        /* palette index of the last terrain brush ("to" for Apply) */

    /* noise tools (N): one tab per terrain layer (TerrainLayer order) */
    bool noise_open;
    int noise_tab;
    bool noise_snapshotted;            /* undo snapshot taken for this session */
    NoiseUI noise_ui[LAYER_TERRAIN_COUNT];
    PopulateParams pop;                /* creatures tab (noise_tab == LAYER_TERRAIN_COUNT) */
    char pop_cmd[256];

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
