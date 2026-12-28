#include "region_doc.h"

#include <stdlib.h>
#include <string.h>

#include "../core/props.h"
#include "../core/util.h"
#include "registry.h"

static void warn(RegionDocReport *rep, const char *msg, int line_no)
{
    if (rep && !rep->first_warning[0])
        snprintf(rep->first_warning, sizeof rep->first_warning, "line %d: %s", line_no, msg);
}

static bool add_entity(Region *r, int type, int x, int y, const char *props, RegionDocReport *rep)
{
    if (r->n_entities >= REGION_MAX_ENTITIES) {
        if (rep) rep->dropped_entities++;
        return false;
    }
    Entity *e = &r->entities[r->n_entities++];
    e->type = (uint16_t)type;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    str_copy(e->props, sizeof e->props, props ? props : "");
    return true;
}

/* Parse "<glyph> <x> <y> [type=<id>] [key=value ...]" */
static bool parse_entity_line(Region *r, const char *line, RegionDocReport *rep, int line_no)
{
    const char *cur = line;
    char tok[1024];
    if (!tok_next(&cur, tok, sizeof tok) || strlen(tok) != 1) return false;
    char glyph = tok[0];
    int type = entity_from_glyph(glyph);

    int coords[2];
    for (int i = 0; i < 2; i++) {
        if (!tok_next(&cur, tok, sizeof tok)) return false;
        char *end;
        long v = strtol(tok, &end, 10);
        if (*end) return false;
        coords[i] = (int)v;
    }
    if (!region_in_bounds(coords[0], coords[1])) {
        warn(rep, "entity out of bounds", line_no);
        return false;
    }

    char props[ENTITY_PROPS_CAP] = "";
    while (tok_next(&cur, tok, sizeof tok)) {
        char *v = tok_split_kv(tok);
        if (!v) continue;
        if (strcmp(tok, "type") == 0) {
            int t = entity_from_id(v);
            if (t < 0) warn(rep, "unknown entity type (using glyph default)", line_no);
            else type = t;
            continue;
        }
        if (!prop_set(props, sizeof props, tok, v)) warn(rep, "entity props too long (truncated)", line_no);
    }
    if (type < 0) {
        warn(rep, "unknown entity glyph", line_no);
        return false;
    }
    if (type == ENT_PLAYER) {
        r->spawn_x = coords[0];
        r->spawn_y = coords[1];
        return true;
    }
    return add_entity(r, type, coords[0], coords[1], props, rep);
}

typedef enum { GRID_NONE, GRID_BASE, GRID_COVER, GRID_FEATURES, GRID_COMBINED, GRID_COVER_TYPES, GRID_FEATURE_TYPES } GridKind;

/* Interpret one grid character. Lenient: any layer's glyph is accepted in
 * any grid and routed to its own layer. `ground` / `ground_cover` fill in
 * what lies beneath feature and entity glyphs in base/combined grids. */
static void apply_cell(Region *r, GridKind kind, int x, int y, char c, int ground, int ground_cover,
                       RegionDocReport *rep, int line_no)
{
    if (kind == GRID_COVER_TYPES || kind == GRID_FEATURE_TYPES) { /* refine class defaults to exact types */
        if (c == ' ' || c == '.') return;
        uint8_t *cell = kind == GRID_COVER_TYPES ? &r->cover[y][x] : &r->feature[y][x];
        if (*cell == TERRAIN_NONE) return;
        int t = terrain_from_class(TERRAIN_DEFS[*cell].glyph, c);
        if (t >= 0) *cell = (uint8_t)t;
        else { if (rep) rep->unknown_glyphs++; warn(rep, "unknown type letter for this class (kept the default)", line_no); }
        return;
    }
    bool lower = kind == GRID_BASE || kind == GRID_COMBINED; /* grid also defines the base */
    if (c == ' ') {
        if (kind == GRID_COVER) r->cover[y][x] = TERRAIN_NONE;
        else if (kind == GRID_FEATURES) r->feature[y][x] = TERRAIN_NONE;
        else r->base[y][x] = (uint8_t)ground;
        return;
    }
    int t = terrain_from_glyph(c);
    if (terrain_is_base(t)) {
        if (kind == GRID_COVER) r->cover[y][x] = TERRAIN_NONE; /* base glyph in an upper grid = empty */
        else if (kind == GRID_FEATURES) r->feature[y][x] = TERRAIN_NONE;
        else r->base[y][x] = (uint8_t)t;
        return;
    }
    if (lower) r->base[y][x] = (uint8_t)ground;
    if (terrain_is_cover(t)) { r->cover[y][x] = (uint8_t)t; return; }
    if (lower && kind == GRID_COMBINED && terrain_is_cover(ground_cover)) r->cover[y][x] = (uint8_t)ground_cover;
    if (terrain_is_feature(t)) { r->feature[y][x] = (uint8_t)t; return; }
    int e = entity_from_glyph(c);
    if (e == ENT_PLAYER) { r->spawn_x = x; r->spawn_y = y; }
    else if (e >= 0) { add_entity(r, e, x, y, "", rep); if (rep) rep->grid_entities++; }
    else { if (rep) rep->unknown_glyphs++; warn(rep, "unknown glyph in grid", line_no); }
}

bool region_doc_parse(Region *r, const char *text, RegionDocReport *rep, char *err, size_t errcap)
{
    if (rep) memset(rep, 0, sizeof *rep);
    region_init(r, TER_DIRT);
    r->name[0] = '\0';
    r->spawn_x = r->spawn_y = -1;

    int ground = TER_DIRT, ground_cover = TERRAIN_NONE;
    enum { HEADER, GRID, ENTITIES, DONE } mode = HEADER;
    GridKind grid = GRID_NONE;
    int grid_row = 0, line_no = 0;
    bool saw_magic = false, saw_any_grid = false, saw_base_grid = false;

    const char *p = text;
    char line[2048];
    while (*p && mode != DONE) {
        size_t n = strcspn(p, "\n");
        size_t copy = n < sizeof line - 1 ? n : sizeof line - 1;
        memcpy(line, p, copy);
        line[copy] = '\0';
        p += n;
        if (*p == '\n') p++;
        line_no++;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = '\0';
        if (is_md_fence(line)) continue; /* tolerate markdown fences from LLMs */

        if (mode == GRID) {
            if (grid_row >= REGION_H) {
                mode = HEADER; /* grid finished; handle this line as a header line */
            } else if (strcmp(line, "entities:") == 0 || strcmp(line, "end") == 0 || strcmp(line, "base:") == 0 ||
                       strcmp(line, "cover:") == 0 || strcmp(line, "features:") == 0 || strcmp(line, "grid:") == 0 ||
                       strcmp(line, "cover_types:") == 0 || strcmp(line, "feature_types:") == 0) {
                mode = HEADER; /* section ended early (short grid) */
            } else {
                for (int x = 0; x < REGION_W; x++) {
                    char c = x < (int)len ? line[x] : ' ';
                    apply_cell(r, grid, x, grid_row, c, ground, ground_cover, rep, line_no);
                }
                grid_row++;
                continue;
            }
            if (grid_row < REGION_H) warn(rep, "grid has fewer than 50 rows (padded)", line_no);
            for (; grid_row < REGION_H; grid_row++)
                for (int x = 0; x < REGION_W; x++) apply_cell(r, grid, x, grid_row, ' ', ground, ground_cover, rep, line_no);
        }

        char *s = str_trim(line);
        if (!*s || s[0] == '#') continue;

        if (mode == ENTITIES) {
            if (strcmp(s, "end") == 0) { mode = DONE; continue; }
            if (!parse_entity_line(r, s, rep, line_no)) {
                if (rep) rep->bad_entity_lines++;
                warn(rep, "bad entity line", line_no);
            }
            continue;
        }

        /* HEADER */
        if (strncmp(s, "REGION", 6) == 0) { saw_magic = true; continue; }
        GridKind gk = strcmp(s, "base:") == 0 ? GRID_BASE : strcmp(s, "cover:") == 0 ? GRID_COVER
                    : strcmp(s, "features:") == 0 ? GRID_FEATURES : strcmp(s, "grid:") == 0 ? GRID_COMBINED
                    : strcmp(s, "cover_types:") == 0 ? GRID_COVER_TYPES : strcmp(s, "feature_types:") == 0 ? GRID_FEATURE_TYPES
                    : GRID_NONE;
        if (gk != GRID_NONE) {
            mode = GRID; grid = gk; grid_row = 0;
            if (gk != GRID_COVER_TYPES && gk != GRID_FEATURE_TYPES) saw_any_grid = true;
            if (gk == GRID_BASE || gk == GRID_COMBINED) saw_base_grid = true;
            continue;
        }
        if (strcmp(s, "entities:") == 0) { mode = ENTITIES; continue; }
        if (strcmp(s, "end") == 0) { mode = DONE; continue; }
        char *colon = strchr(s, ':');
        if (!colon) continue;
        *colon = '\0';
        char *key = str_trim(s), *val = str_trim(colon + 1);
        if (strcmp(key, "name") == 0) str_copy(r->name, sizeof r->name, val);
        else if (strcmp(key, "biome") == 0) str_copy(r->biome, sizeof r->biome, val);
        else if (strcmp(key, "description") == 0) str_copy(r->description, sizeof r->description, val);
        else if (strcmp(key, "ground") == 0) {
            int t = terrain_parse(val);
            if (terrain_is_base(t)) ground = t; else warn(rep, "ground must be a base terrain", line_no);
        } else if (strcmp(key, "ground_cover") == 0) {
            int t = terrain_parse(val);
            if (terrain_is_cover(t) || t == TERRAIN_NONE) ground_cover = t;
            else warn(rep, "ground_cover must be a cover terrain or none", line_no);
        } else if (strcmp(key, "spawn") == 0) {
            int sx, sy;
            if (sscanf(val, "%d %d", &sx, &sy) == 2 && region_in_bounds(sx, sy)) { r->spawn_x = sx; r->spawn_y = sy; }
        }
        /* unknown keys are ignored so the format can grow */
    }
    if (mode == GRID && grid_row < REGION_H) { /* document ended inside a grid */
        warn(rep, "grid has fewer than 50 rows (padded)", line_no);
        for (; grid_row < REGION_H; grid_row++)
            for (int x = 0; x < REGION_W; x++) apply_cell(r, grid, x, grid_row, ' ', ground, ground_cover, rep, line_no);
    }

    if (!saw_magic && !saw_any_grid)
        return set_err(err, errcap, "not a REGION document (no 'REGION' header or grid section)");
    if (!saw_base_grid) memset(r->base, ground, sizeof r->base);
    int bad = region_enforce_constraints(r);
    if (rep) rep->invalid_features = bad;
    if (bad) warn(rep, "cover/features on disallowed ground were removed (see allowed_on in the legend)", line_no);
    if (!r->name[0]) strcpy(r->name, "Untitled region");
    if (r->spawn_x < 0) { r->spawn_x = REGION_W / 2; r->spawn_y = REGION_H / 2; }
    return true;
}

bool region_doc_load(Region *r, const char *path, RegionDocReport *rep, char *err, size_t errcap)
{
    char *text = file_read_all(path, NULL);
    if (!text) return set_err(err, errcap, "cannot read %s", path);
    bool ok = region_doc_parse(r, text, rep, err, errcap);
    free(text);
    return ok;
}

void region_doc_write(const Region *r, FILE *f)
{
    fprintf(f, "REGION v2\n");
    fprintf(f, "name: %s\n", r->name);
    fprintf(f, "biome: %s\n", r->biome);
    fprintf(f, "description: %s\n", r->description);
    fprintf(f, "spawn: %d %d\n", r->spawn_x, r->spawn_y);
    fprintf(f, "base:\n");
    for (int y = 0; y < REGION_H; y++) {
        for (int x = 0; x < REGION_W; x++) fputc(TERRAIN_DEFS[r->base[y][x]].glyph, f);
        fputc('\n', f);
    }
    for (int layer = 0; layer < 2; layer++) {
        fprintf(f, layer == 0 ? "cover:\n" : "features:\n");
        for (int y = 0; y < REGION_H; y++) {
            const uint8_t *row = layer == 0 ? r->cover[y] : r->feature[y];
            int last = REGION_W - 1; /* trim trailing "empty" spaces */
            while (last >= 0 && row[last] == TERRAIN_NONE) last--;
            for (int x = 0; x <= last; x++) fputc(row[x] == TERRAIN_NONE ? ' ' : TERRAIN_DEFS[row[x]].glyph, f);
            fputc('\n', f);
        }
        /* exact types: a letter per tile whose type isn't its class default */
        bool any = false;
        for (int y = 0; y < REGION_H && !any; y++)
            for (int x = 0; x < REGION_W && !any; x++) {
                int t = layer == 0 ? r->cover[y][x] : r->feature[y][x];
                any = t != TERRAIN_NONE && !terrain_is_class_default(t);
            }
        if (!any) continue;
        fprintf(f, layer == 0 ? "cover_types:\n" : "feature_types:\n");
        for (int y = 0; y < REGION_H; y++) {
            char buf[REGION_W + 1];
            int last = -1;
            for (int x = 0; x < REGION_W; x++) {
                int t = layer == 0 ? r->cover[y][x] : r->feature[y][x];
                buf[x] = (t == TERRAIN_NONE || terrain_is_class_default(t)) ? ' ' : TERRAIN_DEFS[t].sub;
                if (buf[x] != ' ') last = x;
            }
            buf[last + 1] = '\0';
            fprintf(f, "%s\n", buf);
        }
    }
    fprintf(f, "entities:\n");
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        const EntityDef *d = &ENTITY_DEFS[e->type];
        fprintf(f, "%c %d %d type=%s%s%s\n", d->glyph, e->x, e->y, d->id, e->props[0] ? " " : "", e->props);
    }
    fprintf(f, "end\n");
}

bool region_doc_save(const Region *r, const char *path, char *err, size_t errcap)
{
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return set_err(err, errcap, "cannot write %s", tmp);
    region_doc_write(r, f);
    if (fclose(f) != 0) return set_err(err, errcap, "write failed for %s", tmp);
    remove(path);
    if (rename(tmp, path) != 0) return set_err(err, errcap, "cannot rename %s -> %s", tmp, path);
    return true;
}

void region_write_ascii(const Region *r, FILE *f, bool show_spawn)
{
    for (int y = 0; y < REGION_H; y++) {
        for (int x = 0; x < REGION_W; x++) fputc(region_glyph_at(r, x, y, show_spawn), f);
        fputc('\n', f);
    }
}
