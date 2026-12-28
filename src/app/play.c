/*
 * play.c — play-test mode: walk the edited region from the player's view.
 *
 * Deliberately minimal for now: movement, collision, door opening and a
 * 25x25 viewport that follows the player. Gameplay verbs and inter-region
 * travel come later (see docs/ARCHITECTURE.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../render/map_view.h"
#include "../world/registry.h"
#include "app.h"

#define VIEW_TILES 25
#define PLAY_PX 32 /* 25 * 32 = 800 */
#define PANEL_X 800

static const char *entity_display_name(const Entity *e, char *buf, size_t cap)
{
    if (prop_get(e->props, "name", buf, cap)) return buf;
    snprintf(buf, cap, "%s", ENTITY_DEFS[e->type].name);
    return buf;
}

void play_start(App *a)
{
    Play *p = &a->play;
    if (!p->world) p->world = malloc(sizeof(Region));
    if (!p->world) { app_set_status(a, true, "Out of memory"); return; }
    memcpy(p->world, a->region, sizeof(Region));
    p->px = a->region->spawn_x;
    p->py = a->region->spawn_y;
    p->turn = 0;
    if (region_passable(p->world, p->px, p->py))
        snprintf(p->message, sizeof p->message, "You arrive in %s.", p->world->name);
    else
        snprintf(p->message, sizeof p->message, "Warning: the spawn point is on a blocked tile. Move the '@' in the editor.");
    a->mode = MODE_PLAY;
}

void play_free(App *a)
{
    free(a->play.world);
    a->play.world = NULL;
}

static void try_move(App *a, int dx, int dy)
{
    Play *p = &a->play;
    Region *w = p->world;
    int nx = p->px + dx, ny = p->py + dy;
    char name[128];

    if (!region_in_bounds(nx, ny)) {
        snprintf(p->message, sizeof p->message, "The edge of the region. (Travel to new regions comes next.)");
        return;
    }
    if (w->feature[ny][nx] == TER_DOOR || w->feature[ny][nx] == TER_GATE) {
        bool gate = w->feature[ny][nx] == TER_GATE;
        w->feature[ny][nx] = gate ? TER_GATE_OPEN : TER_DOOR_OPEN;
        snprintf(p->message, sizeof p->message, gate ? "You open the gate." : "You open the door.");
        p->turn++;
        return;
    }
    int ent = region_entity_at(w, nx, ny);
    if (ent >= 0 && (ENTITY_DEFS[w->entities[ent].type].flags & E_BLOCKS)) {
        snprintf(p->message, sizeof p->message, "%s is in the way.", entity_display_name(&w->entities[ent], name, sizeof name));
        return;
    }
    if (!region_walkable(w, nx, ny)) {
        int f = w->feature[ny][nx], c = w->cover[ny][nx];
        int t = terrain_is_feature(f) && !(TERRAIN_DEFS[f].flags & (T_WALK | T_SPAN)) ? f
              : terrain_is_cover(c) && !(TERRAIN_DEFS[c].flags & T_WALK) ? c : w->base[ny][nx];
        snprintf(p->message, sizeof p->message, "%s blocks your path.", TERRAIN_DEFS[t].name);
        return;
    }
    p->px = nx;
    p->py = ny;
    p->turn++;
    p->message[0] = '\0';
    if (ent >= 0) snprintf(p->message, sizeof p->message, "You see %s here.", entity_display_name(&w->entities[ent], name, sizeof name));
}

void play_handle_event(App *a, const SDL_Event *ev)
{
    if (ev->type != SDL_KEYDOWN) return;
    switch (ev->key.keysym.sym) {
    case SDLK_ESCAPE: case SDLK_p: case SDLK_F5:
        a->mode = MODE_EDITOR;
        app_set_status(a, false, "Back in the editor (play-test changes were discarded).");
        break;
    case SDLK_UP: case SDLK_w: case SDLK_k: case SDLK_KP_8: try_move(a, 0, -1); break;
    case SDLK_DOWN: case SDLK_s: case SDLK_j: case SDLK_KP_2: try_move(a, 0, 1); break;
    case SDLK_LEFT: case SDLK_a: case SDLK_h: case SDLK_KP_4: try_move(a, -1, 0); break;
    case SDLK_RIGHT: case SDLK_d: case SDLK_l: case SDLK_KP_6: try_move(a, 1, 0); break;
    case SDLK_y: case SDLK_KP_7: try_move(a, -1, -1); break;
    case SDLK_u: case SDLK_KP_9: try_move(a, 1, -1); break;
    case SDLK_b: case SDLK_KP_1: try_move(a, -1, 1); break;
    case SDLK_n: case SDLK_KP_3: try_move(a, 1, 1); break;
    default: break;
    }
}

void play_draw(App *a)
{
    Play *p = &a->play;
    Gfx *g = &a->gfx;
    MapView v = { 0 };
    v.view_w = v.view_h = VIEW_TILES;
    v.view_x = SDL_clamp(p->px - VIEW_TILES / 2, 0, REGION_W - VIEW_TILES);
    v.view_y = SDL_clamp(p->py - VIEW_TILES / 2, 0, REGION_H - VIEW_TILES);
    v.tile_px = PLAY_PX;
    v.ascii = a->ascii;
    v.player_x = p->px;
    v.player_y = p->py;
    map_view_draw(g, p->world, &v);

    const int x = PANEL_X + 14, w = GFX_W - PANEL_X - 28;
    char buf[256], name[128];
    gfx_fill(g, PANEL_X, 0, GFX_W - PANEL_X, GFX_H, COL_PANEL);
    gfx_text(g, x, 8, a->ascii ? "PLAY TEST  [ASCII]" : "PLAY TEST  [TILES]", COL_ACCENT);
    int y = 40;
    gfx_text(g, x, y, p->world->name, COL_TEXT);
    y += FONT_H;
    if (p->world->description[0]) y += gfx_text_wrap(g, x, y, w, p->world->description, COL_DIM);
    y += 10;
    snprintf(buf, sizeof buf, "Position (%d,%d)   Turn %d", p->px, p->py, p->turn);
    gfx_text(g, x, y, buf, COL_TEXT);
    y += FONT_H;
    int b = p->world->base[p->py][p->px], c = p->world->cover[p->py][p->px], f = p->world->feature[p->py][p->px];
    int n = snprintf(buf, sizeof buf, "Standing on: ");
    if (terrain_is_feature(f)) n += snprintf(buf + n, sizeof buf - (size_t)n, "%s, ", TERRAIN_DEFS[f].name);
    if (terrain_is_cover(c)) n += snprintf(buf + n, sizeof buf - (size_t)n, "%s, ", TERRAIN_DEFS[c].name);
    snprintf(buf + n, sizeof buf - (size_t)n, "%s", TERRAIN_DEFS[b].name);
    gfx_text(g, x, y, buf, COL_DIM);
    y += FONT_H + 10;

    gfx_text(g, x, y, "Nearby:", COL_DIM);
    y += FONT_H;
    int shown = 0;
    for (int i = 0; i < p->world->n_entities && shown < 10; i++) {
        const Entity *e = &p->world->entities[i];
        if (abs(e->x - p->px) > 3 || abs(e->y - p->py) > 3) continue;
        snprintf(buf, sizeof buf, " %c %s", ENTITY_DEFS[e->type].glyph, entity_display_name(e, name, sizeof name));
        gfx_text(g, x, y, buf, COL_TEXT);
        y += FONT_H;
        shown++;
    }
    if (!shown) { gfx_text(g, x, y, " (nothing)", COL_DIM); y += FONT_H; }

    y += 10;
    if (p->message[0]) gfx_text_wrap(g, x, y, w, p->message, COL_ACCENT);

    gfx_text(g, x, GFX_H - 3 * FONT_H - 8, "Arrows/WASD/numpad move, YUBN diagonals", COL_DIM);
    gfx_text(g, x, GFX_H - 2 * FONT_H - 8, "Tab ASCII view   F11 fullscreen", COL_DIM);
    gfx_text(g, x, GFX_H - FONT_H - 8, "Esc / P  back to editor", COL_DIM);
}
