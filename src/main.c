/*
 * main.c — entry point.
 *
 *   asciigame [--region PATH]                 open the level editor (P = play-test)
 *   asciigame --dump-legend [--json]          print the shared tile/entity legend
 *   asciigame --commands                      list every edit command with its usage
 *   asciigame --check                         validate the registry
 *   asciigame --print [--region PATH]         print the region as combined ASCII
 *   asciigame --walkmap [--region PATH]       print passability ('.' passable, '#' blocked)
 *   asciigame --validate [--region PATH]      reachability / unreachable-entity report
 *   asciigame --apply SCRIPT [--region PATH] [--out PATH]
 *                                             run an edit-command script headlessly
 *   asciigame --screenshot OUT.bmp [--play] [--ascii] [--layers base|cover|features|all]
 *             [--noise-panel] [--region PATH]
 *                                             render one frame to a BMP (docs/figures)
 *
 * The headless modes need no window and are what tools / a narrative director
 * prototype can call to exercise the editing API.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app.h"
#include "core/util.h"
#include "cmd/edit_cmd.h"
#include "gen/gen.h"
#include "world/region_doc.h"
#include "world/registry.h"

#define DEFAULT_REGION "data/regions/start.txt"

static Region *load_or_blank(const char *path, bool verbose)
{
    Region *r = malloc(sizeof(Region));
    if (!r) return NULL;
    char err[256];
    RegionDocReport rep;
    FILE *probe = fopen(path, "rb");
    if (!probe) {
        region_init(r, TER_DIRT);
        memset(r->cover, TER_GRASS, sizeof r->cover); /* start as a meadow */
        str_copy(r->name, sizeof r->name, "Starting Region");
        if (verbose) fprintf(stderr, "%s not found: starting a blank region\n", path);
        return r;
    }
    fclose(probe);
    if (!region_doc_load(r, path, &rep, err, sizeof err)) {
        fprintf(stderr, "error loading %s: %s\n", path, err);
        free(r);
        return NULL;
    }
    if (verbose && rep.first_warning[0]) fprintf(stderr, "%s: warning: %s\n", path, rep.first_warning);
    return r;
}

static int run_apply(const char *script_path, const char *region_path, const char *out_path)
{
    Region *r = load_or_blank(region_path, true);
    if (!r) return 1;
    char *script = file_read_all(script_path, NULL);
    if (!script) { fprintf(stderr, "cannot read %s\n", script_path); free(r); return 1; }
    EditScriptReport rep;
    edit_cmd_exec_script(r, script, &rep);
    free(script);
    fprintf(stderr, "applied %d command(s), %d failed%s%s\n", rep.executed, rep.failed,
            rep.failed ? "; first error: " : "", rep.first_error);
    int rc = rep.failed ? 2 : 0;
    if (out_path) {
        char err[256];
        if (!region_doc_save(r, out_path, err, sizeof err)) { fprintf(stderr, "%s\n", err); rc = 1; }
    } else {
        region_doc_write(r, stdout);
    }
    free(r);
    return rc;
}

static const char *find_assets(void)
{
    static char path[1024];
    FILE *f = fopen("assets/tiles.bmp", "rb");
    if (f) { fclose(f); return "assets"; }
    char *base = SDL_GetBasePath(); /* e.g. <repo>/build/ */
    if (base) {
        snprintf(path, sizeof path, "%s../assets", base);
        SDL_free(base);
        return path;
    }
    return "assets";
}

typedef struct { const char *screenshot; bool play; bool ascii; int layers; bool noise_panel; int tab; bool has_sel; int sel[4]; int tool; } GuiOpts;

static bool save_screenshot(Gfx *g, const char *path)
{
    int w, h;
    SDL_GetRendererOutputSize(g->renderer, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return false;
    bool ok = SDL_RenderReadPixels(g->renderer, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0 &&
              SDL_SaveBMP(s, path) == 0;
    SDL_FreeSurface(s);
    if (!ok) fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    return ok;
}

static int run_gui(const char *region_path, GuiOpts opts)
{
    static App app; /* large; keep off the stack */
    memset(&app, 0, sizeof app);
    str_copy(app.region_path, sizeof app.region_path, region_path);
    app.region = load_or_blank(region_path, true);
    if (!app.region) return 1;

    if (!gfx_init(&app.gfx, "asciiGame — level editor", find_assets())) return 1;
    editor_init(&app);
    app.running = true;
    app.mode = MODE_EDITOR;
    app.ascii = opts.ascii;
    if (opts.layers) app.editor.layers = opts.layers;
    if (opts.noise_panel) { /* simulate pressing N */
        SDL_Event ev = { 0 };
        ev.type = SDL_KEYDOWN;
        ev.key.keysym.sym = SDLK_n;
        editor_handle_event(&app, &ev);
    }
    app.editor.noise_tab = opts.tab;
    if (opts.tool >= 0) { /* simulate pressing T and choosing a tool */
        SDL_Event ev = { 0 };
        ev.type = SDL_KEYDOWN;
        ev.key.keysym.sym = SDLK_t;
        editor_handle_event(&app, &ev);
        app.editor.tool = opts.tool;
    }
    if (opts.has_sel) {
        app.editor.has_sel = true;
        app.editor.sel_x0 = opts.sel[0]; app.editor.sel_y0 = opts.sel[1];
        app.editor.sel_x1 = opts.sel[2]; app.editor.sel_y1 = opts.sel[3];
    }
    if (opts.play) play_start(&app);
    if (opts.screenshot) {
        gfx_clear(&app.gfx, COL_BG);
        if (app.mode == MODE_EDITOR) editor_draw(&app);
        else play_draw(&app);
        bool ok = save_screenshot(&app.gfx, opts.screenshot);
        app.running = false;
        if (!ok) return 1;
    }

    while (app.running) {
        SDL_Event ev;
        bool got = SDL_WaitEventTimeout(&ev, 50);
        while (got) {
            if (ev.type == SDL_QUIT) {
                if (app.editor.dirty && app.mode == MODE_EDITOR && !app.editor.confirm_quit) {
                    app.editor.confirm_quit = true;
                    app_set_status(&app, true, "Unsaved changes! Close again to quit without saving.");
                } else {
                    app.running = false;
                }
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11) {
                gfx_toggle_fullscreen(&app.gfx);
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_TAB &&
                       !(app.mode == MODE_EDITOR && app.editor.console_open)) {
                app.ascii = !app.ascii;
            } else if (app.mode == MODE_EDITOR) {
                editor_handle_event(&app, &ev);
            } else {
                play_handle_event(&app, &ev);
            }
            got = SDL_PollEvent(&ev);
        }

        gfx_clear(&app.gfx, COL_BG);
        if (app.mode == MODE_EDITOR) editor_draw(&app);
        else play_draw(&app);
        gfx_present(&app.gfx);
    }

    editor_free(&app);
    play_free(&app);
    gfx_shutdown(&app.gfx);
    free(app.region);
    return 0;
}

int main(int argc, char **argv)
{
    const char *region_path = DEFAULT_REGION, *apply = NULL, *out = NULL;
    bool legend = false, json = false, check = false, print = false, walkmap = false, validate = false;
    GuiOpts gui = { NULL, false, false, 0, false, 0, false, { 0, 0, 0, 0 }, -1 };

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool has_next = i + 1 < argc;
        if (strcmp(a, "--region") == 0 && has_next) region_path = argv[++i];
        else if (strcmp(a, "--apply") == 0 && has_next) apply = argv[++i];
        else if (strcmp(a, "--out") == 0 && has_next) out = argv[++i];
        else if (strcmp(a, "--dump-legend") == 0) legend = true;
        else if (strcmp(a, "--commands") == 0) { edit_cmd_write_help(stdout); return 0; }
        else if (strcmp(a, "--json") == 0) json = true;
        else if (strcmp(a, "--check") == 0) check = true;
        else if (strcmp(a, "--print") == 0) print = true;
        else if (strcmp(a, "--walkmap") == 0) walkmap = true;
        else if (strcmp(a, "--validate") == 0) validate = true;
        else if (strcmp(a, "--screenshot") == 0 && has_next) gui.screenshot = argv[++i];
        else if (strcmp(a, "--play") == 0) gui.play = true;
        else if (strcmp(a, "--ascii") == 0) gui.ascii = true;
        else if (strcmp(a, "--noise-panel") == 0) gui.noise_panel = true;
        else if (strcmp(a, "--feature-noise-panel") == 0) { gui.noise_panel = true; gui.tab = 2; }
        else if (strcmp(a, "--creature-panel") == 0) { gui.noise_panel = true; gui.tab = 3; }
        else if (strcmp(a, "--tools") == 0 && has_next) gui.tool = atoi(argv[++i]); /* screenshot: open Tools panel on tool N */
        else if (strcmp(a, "--select") == 0 && i + 4 < argc) { /* screenshot helper: show a selection */
            gui.sel[0] = atoi(argv[++i]); gui.sel[1] = atoi(argv[++i]); gui.sel[2] = atoi(argv[++i]); gui.sel[3] = atoi(argv[++i]);
            gui.has_sel = true;
        }
        else if (strcmp(a, "--layers") == 0 && has_next) {
            const char *l = argv[++i]; /* base | features | all */
            gui.layers = strcmp(l, "base") == 0 ? 1 : strcmp(l, "cover") == 0 ? 2 : strcmp(l, "features") == 0 ? 4 | 8 : 15;
        }
        else {
            fprintf(stderr, "usage: %s [--region PATH] [--dump-legend [--json]] [--check] [--print] [--walkmap] [--validate]\n"
                            "       %*s [--screenshot OUT.bmp [--play] [--ascii] [--layers base|cover|features|all] [--noise-panel]]\n"
                            "       %*s [--apply SCRIPT [--out PATH]]\n", argv[0], (int)strlen(argv[0]), "", (int)strlen(argv[0]), "");
            return 1;
        }
    }

    char err[256];
    if (!registry_check(err, sizeof err)) {
        fprintf(stderr, "registry error: %s\n", err);
        return 1;
    }
    if (check) { printf("registry ok: %d terrain types, %d entity types\n", TER_COUNT, ENT_COUNT); return 0; }
    if (legend) { registry_write_legend(stdout, json); return 0; }
    if (apply) return run_apply(apply, region_path, out);
    if (validate) {
        Region *r = load_or_blank(region_path, true);
        if (!r) return 1;
        char buf[512];
        gen_validate_text(r, buf, sizeof buf);
        printf("%s\n", buf);
        free(r);
        return 0;
    }
    if (print || walkmap) {
        Region *r = load_or_blank(region_path, true);
        if (!r) return 1;
        if (print) region_write_ascii(r, stdout, true);
        else /* '.' = passable, '#' = blocked (terrain or blocking entity) */
            for (int y = 0; y < REGION_H; y++) {
                for (int x = 0; x < REGION_W; x++) putchar(region_passable(r, x, y) ? '.' : '#');
                putchar('\n');
            }
        free(r);
        return 0;
    }
    return run_gui(region_path, gui);
}
