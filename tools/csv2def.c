/*
 * csv2def — turns the registry spreadsheets in data/registry/ into the C
 * X-macro headers the engine compiles (run by `make`; no need to call it).
 *
 *   csv2def <registry dir> <output dir>
 *
 * Reads terrain.csv, terrain_groups.csv, entities.csv, variants.csv and
 * spawns.csv, checks them (unknown ids, flags, groups, bad numbers, wrong row
 * order) and reports problems as  file:line: message. Writes terrain.def,
 * terrain_layers.h, entities.def, variants.def and spawns.def, but only
 * rewrites a file whose content changed, so editing one sheet rebuilds only
 * what depends on it. Column meanings: data/registry/README.md.
 */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 512
#define MAX_COLS 24
#define FIELD_CAP 1024

typedef struct {
    int line;
    int n;
    char f[MAX_COLS][FIELD_CAP];
} Row;

typedef struct {
    const char *path;
    int n;
    Row *rows; /* rows[0] is the header */
} Sheet;

static int g_errors;

static void err(const char *path, int line, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "%s:%d: ", path, line);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    g_errors++;
}

/* ---- CSV reading (RFC 4180: quoted fields, "" escapes) ------------------ */
static Sheet read_csv(const char *dir, const char *name)
{
    static char path[4096];
    Sheet s = { 0 };
    snprintf(path, sizeof path, "%s/%s", dir, name);
    char *copy = malloc(strlen(path) + 1);
    strcpy(copy, path);
    s.path = copy;
    s.rows = calloc(MAX_ROWS, sizeof(Row));
    FILE *fp = fopen(path, "rb");
    if (!fp) { err(path, 0, "cannot open"); return s; }
    int c, line = 1;
    while (s.n < MAX_ROWS) {
        Row *r = &s.rows[s.n];
        memset(r, 0, sizeof *r);
        r->line = line;
        int col = 0, len = 0, quoted = 0, any = 0;
        for (;;) {
            c = fgetc(fp);
            if (c == EOF) break;
            any = 1;
            if (quoted) {
                if (c == '"') {
                    int d = fgetc(fp);
                    if (d == '"') { if (len < FIELD_CAP - 1) r->f[col][len++] = '"'; }
                    else { quoted = 0; if (d != EOF) ungetc(d, fp); }
                } else {
                    if (c == '\n') line++;
                    if (len < FIELD_CAP - 1) r->f[col][len++] = (char)c;
                }
                continue;
            }
            if (c == '"' && len == 0) { quoted = 1; continue; }
            if (c == ',') {
                r->f[col][len] = '\0';
                if (++col >= MAX_COLS) { err(path, line, "too many columns"); col = MAX_COLS - 1; }
                len = 0;
                continue;
            }
            if (c == '\r') continue;
            if (c == '\n') { line++; break; }
            if (len < FIELD_CAP - 1) r->f[col][len++] = (char)c;
        }
        r->f[col][len] = '\0';
        r->n = col + 1;
        if (!any) break;
        if (r->n == 1 && r->f[0][0] == '\0') { if (c == EOF) break; continue; } /* blank line */
        s.n++;
        if (c == EOF) break;
    }
    fclose(fp);
    return s;
}

/* Column index by header name; reports a missing column. */
static int column(const Sheet *s, const char *name)
{
    if (s->n == 0) return 0;
    for (int i = 0; i < s->rows[0].n; i++)
        if (strcmp(s->rows[0].f[i], name) == 0) return i;
    err(s->path, 1, "missing column '%s'", name);
    return 0;
}

static const char *cell(const Row *r, int col) { return col < r->n ? r->f[col] : ""; }

static int is_id(const char *s)
{
    if (!*s) return 0;
    for (; *s; s++)
        if (!(islower((unsigned char)*s) || isdigit((unsigned char)*s) || *s == '_')) return 0;
    return 1;
}

static void upper(const char *s, char *out)
{
    while (*s) *out++ = (char)toupper((unsigned char)*s++);
    *out = '\0';
}

static int to_int(const Sheet *s, const Row *r, int col, const char *what, int lo, int hi)
{
    const char *v = cell(r, col);
    char *end;
    long x = strtol(v, &end, 10);
    if (!*v || *end || x < lo || x > hi) { err(s->path, r->line, "%s must be a whole number %d..%d (got '%s')", what, lo, hi, v); return lo; }
    return (int)x;
}

static int yes_no(const Sheet *s, const Row *r, int col, const char *what)
{
    const char *v = cell(r, col);
    if (strcmp(v, "yes") == 0) return 1;
    if (strcmp(v, "no") == 0 || !*v) return 0;
    err(s->path, r->line, "%s must be yes or no (got '%s')", what, v);
    return 0;
}

/* C string / char literal escaping */
static void put_str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

static void put_chr(FILE *f, char c)
{
    if (c == '\'' || c == '\\') fprintf(f, "'\\%c'", c);
    else fprintf(f, "'%c'", c);
}

/* ---- output: write NAME.tmp, replace NAME only if the content changed --- */
static char g_tmp[4200], g_dst[4096];

static FILE *out_begin(const char *dir, const char *name)
{
    snprintf(g_dst, sizeof g_dst, "%s/%s", dir, name);
    snprintf(g_tmp, sizeof g_tmp, "%s.tmp", g_dst);
    FILE *f = fopen(g_tmp, "wb");
    if (!f) { err(g_tmp, 0, "cannot write"); exit(1); }
    fprintf(f, "/* GENERATED by tools/csv2def.c from the CSV files in data/registry. Edit those, not this file. */\n");
    return f;
}

static char *slurp(const char *path, long *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)*n + 1);
    *n = (long)fread(buf, 1, (size_t)*n, f);
    fclose(f);
    return buf;
}

static void out_end(FILE *f)
{
    fclose(f);
    long a = 0, b = 0;
    char *nw = slurp(g_tmp, &a), *old = slurp(g_dst, &b);
    int same = old && a == b && memcmp(nw, old, (size_t)a) == 0;
    free(nw);
    free(old);
    if (same) { remove(g_tmp); return; }
    remove(g_dst);
    if (rename(g_tmp, g_dst) != 0) err(g_dst, 0, "cannot replace");
}

/* ---- terrain ------------------------------------------------------------ */
static const char *LAYERS[] = { "base", "cover", "feature" };
static const char *LAYER_C[] = { "LAYER_BASE", "LAYER_COVER", "LAYER_FEATURE" };
static const struct { const char *name, *c; } FLAGS[] = {
    { "walk", "T_WALK" }, { "opaque", "T_OPAQUE" }, { "water", "T_WATER" }, { "door", "T_DOOR" },
    { "span", "T_SPAN" }, { "hazard", "T_HAZARD" }, { "scatter", "T_SCATTER" }, { "dense", "T_DENSE" },
};

static char t_id[MAX_ROWS][64];
static int t_layer[MAX_ROWS];
static int t_n;

static int terrain_index(const char *id)
{
    for (int i = 0; i < t_n; i++)
        if (strcmp(t_id[i], id) == 0) return i;
    return -1;
}

/* Next space-separated token of *p into tok (reentrant, unlike strtok). */
static int next_token(const char **p, char *tok, size_t cap)
{
    while (**p == ' ') (*p)++;
    if (!**p) return 0;
    size_t n = 0;
    while (**p && **p != ' ') {
        if (n + 1 < cap) tok[n++] = **p;
        (*p)++;
    }
    tok[n] = '\0';
    return 1;
}

/* Expand an allowed_on list (ids and group names, space separated) into
 * "ON(A) | ON(B)"; groups may contain groups. */
static void expand_allowed(const Sheet *s, const Row *r, const Sheet *groups, const char *list, int depth,
                           char *out, size_t cap, int *count)
{
    char tok[FIELD_CAP];
    for (const char *p = list; next_token(&p, tok, sizeof tok);) {
        int t = terrain_index(tok);
        if (t >= 0) {
            if (t_layer[t] == 2) { err(s->path, r->line, "allowed_on: '%s' is a feature; list bases and covers", tok); continue; }
            char up[64];
            upper(tok, up);
            size_t n = strlen(out);
            snprintf(out + n, cap - n, "%sON(%s)", *count ? " | " : "", up);
            (*count)++;
            continue;
        }
        int found = 0;
        for (int g = 1; g < groups->n && depth < 8; g++)
            if (strcmp(groups->rows[g].f[0], tok) == 0) {
                expand_allowed(s, r, groups, cell(&groups->rows[g], 1), depth + 1, out, cap, count);
                found = 1;
                break;
            }
        if (!found) err(s->path, r->line, "allowed_on: unknown terrain or group '%s'", tok);
    }
}

static void gen_terrain(const char *in, const char *out)
{
    Sheet s = read_csv(in, "terrain.csv"), groups = read_csv(in, "terrain_groups.csv");
    int c_layer = column(&s, "layer"), c_id = column(&s, "id"), c_glyph = column(&s, "glyph"), c_sub = column(&s, "sub"),
        c_name = column(&s, "name"), c_sheet = column(&s, "sheet"), c_col = column(&s, "col"), c_row = column(&s, "row"),
        c_r = column(&s, "r"), c_g = column(&s, "g"), c_b = column(&s, "b"), c_op = column(&s, "opaque"),
        c_on = column(&s, "allowed_on"), c_fl = column(&s, "flags"), c_desc = column(&s, "description");
    /* first pass: ids and layers, so allowed_on can refer to any row */
    int last_layer = 0;
    for (int i = 1; i < s.n; i++) {
        const Row *r = &s.rows[i];
        int L = -1;
        for (int k = 0; k < 3; k++)
            if (strcmp(cell(r, c_layer), LAYERS[k]) == 0) L = k;
        if (L < 0) { err(s.path, r->line, "layer must be base, cover or feature (got '%s')", cell(r, c_layer)); L = last_layer; }
        if (L < last_layer) err(s.path, r->line, "rows must be ordered: all bases, then covers, then features");
        last_layer = L;
        const char *id = cell(r, c_id);
        if (!is_id(id)) err(s.path, r->line, "id '%s' must be lowercase letters, digits and _", id);
        if (terrain_index(id) >= 0) err(s.path, r->line, "duplicate id '%s'", id);
        snprintf(t_id[t_n], sizeof t_id[t_n], "%s", id);
        t_layer[t_n++] = L;
    }
    for (int g = 1; g < groups.n; g++)
        if (terrain_index(groups.rows[g].f[0]) >= 0) err(groups.path, groups.rows[g].line, "group name '%s' is also a terrain id", groups.rows[g].f[0]);

    FILE *f = out_begin(out, "terrain.def");
    fprintf(f, "/* TERRAIN(layer, ID, glyph, sub, \"id\", \"Name\", sprite, r, g, b, a, allowed_on, flags, \"description\") */\n");
    int first_cover = -1, first_feature = -1;
    for (int i = 1; i < s.n; i++) {
        const Row *r = &s.rows[i];
        int L = t_layer[i - 1];
        if (L == 1 && first_cover < 0) first_cover = i - 1;
        if (L == 2 && first_feature < 0) first_feature = i - 1;
        const char *g = cell(r, c_glyph), *sub = cell(r, c_sub);
        if (strlen(g) != 1 || g[0] <= ' ' || g[0] > '~' || g[0] == '`')
            err(s.path, r->line, "glyph must be one printable character (not space or backtick)");
        if (strlen(sub) != 1 || !islower((unsigned char)sub[0])) err(s.path, r->line, "sub must be one lowercase letter");
        int sheet = to_int(&s, r, c_sheet, "sheet", 0, 3), col = to_int(&s, r, c_col, "col", 0, 99),
            row = to_int(&s, r, c_row, "row", 0, 99);
        int R = to_int(&s, r, c_r, "r", 0, 255), G = to_int(&s, r, c_g, "g", 0, 255), B = to_int(&s, r, c_b, "b", 0, 255);
        int A = L == 0 ? 255 : (L == 1 && yes_no(&s, r, c_op, "opaque")) ? 255 : 0;
        char allowed[4096] = "";
        int count = 0;
        if (L == 0 && *cell(r, c_on)) err(s.path, r->line, "bases stand on nothing: leave allowed_on empty");
        if (L > 0) {
            expand_allowed(&s, r, &groups, cell(r, c_on), 0, allowed, sizeof allowed, &count);
            if (!count) err(s.path, r->line, "allowed_on is empty: list what this %s may lie/stand on", LAYERS[L]);
        }
        char flags[256] = "";
        char tok[64];
        for (const char *p = cell(r, c_fl); next_token(&p, tok, sizeof tok);) {
            const char *cf = NULL;
            for (size_t k = 0; k < sizeof FLAGS / sizeof FLAGS[0]; k++)
                if (strcmp(tok, FLAGS[k].name) == 0) cf = FLAGS[k].c;
            if (!cf) { err(s.path, r->line, "unknown flag '%s'", tok); continue; }
            size_t n = strlen(flags);
            snprintf(flags + n, sizeof flags - n, "%s%s", n ? " | " : "", cf);
        }
        char up[64];
        upper(cell(r, c_id), up);
        fprintf(f, "TERRAIN(%s, %s, ", LAYER_C[L], up);
        put_chr(f, g[0]);
        fprintf(f, ", ");
        put_chr(f, sub[0]);
        fprintf(f, ", ");
        put_str(f, cell(r, c_id));
        fprintf(f, ", ");
        put_str(f, cell(r, c_name));
        fprintf(f, ", SPR(%d, %d, %d), %d, %d, %d, %d, %s, %s, ", sheet, col, row, R, G, B, A, count ? allowed : "0u",
                *flags ? flags : "0");
        put_str(f, cell(r, c_desc));
        fprintf(f, ")\n");
    }
    out_end(f);

    if (first_cover < 0 || first_feature < 0) err(s.path, 0, "need at least one base, cover and feature");
    char a[64] = "", b[64] = "";
    if (first_cover >= 0) upper(t_id[first_cover], a);
    if (first_feature >= 0) upper(t_id[first_feature], b);
    f = out_begin(out, "terrain_layers.h");
    fprintf(f, "#define TER_BASE_END TER_%s  /* first cover */\n#define TER_COVER_END TER_%s /* first feature */\n", a, b);
    out_end(f);
}

/* ---- entities ----------------------------------------------------------- */
static char e_id[MAX_ROWS][64];
static int e_n;

static int entity_index(const char *id)
{
    for (int i = 0; i < e_n; i++)
        if (strcmp(e_id[i], id) == 0) return i;
    return -1;
}

static void gen_entities(const char *in, const char *out)
{
    static const char *CLASSES[] = { "player", "npc", "creature", "feature", "item" };
    static const char *CLASSES_C[] = { "EC_PLAYER", "EC_NPC", "EC_CREATURE", "EC_FEATURE", "EC_ITEM" };
    Sheet s = read_csv(in, "entities.csv");
    int c_id = column(&s, "id"), c_glyph = column(&s, "glyph"), c_name = column(&s, "name"), c_cls = column(&s, "class"),
        c_sheet = column(&s, "sheet"), c_col = column(&s, "col"), c_row = column(&s, "row"), c_bl = column(&s, "blocks"),
        c_desc = column(&s, "description");
    FILE *f = out_begin(out, "entities.def");
    fprintf(f, "/* ENTITY(ID, glyph, \"id\", \"Name\", class, sprite, flags, \"description\") */\n");
    for (int i = 1; i < s.n; i++) {
        const Row *r = &s.rows[i];
        const char *id = cell(r, c_id), *g = cell(r, c_glyph);
        if (!is_id(id)) err(s.path, r->line, "id '%s' must be lowercase letters, digits and _", id);
        if (entity_index(id) >= 0) err(s.path, r->line, "duplicate id '%s'", id);
        if (terrain_index(id) >= 0) err(s.path, r->line, "id '%s' is also a terrain id", id);
        snprintf(e_id[e_n++], 64, "%s", id);
        if (strlen(g) != 1 || g[0] <= ' ' || g[0] > '~' || g[0] == '`')
            err(s.path, r->line, "glyph must be one printable character (not space or backtick)");
        int cls = -1;
        for (int k = 0; k < 5; k++)
            if (strcmp(cell(r, c_cls), CLASSES[k]) == 0) cls = k;
        if (cls < 0) { err(s.path, r->line, "class must be player, npc, creature, feature or item"); cls = 0; }
        int sheet = to_int(&s, r, c_sheet, "sheet", 0, 3), col = to_int(&s, r, c_col, "col", 0, 99),
            row = to_int(&s, r, c_row, "row", 0, 99);
        char up[64];
        upper(id, up);
        fprintf(f, "ENTITY(%s, ", up);
        put_chr(f, g[0]);
        fprintf(f, ", ");
        put_str(f, id);
        fprintf(f, ", ");
        put_str(f, cell(r, c_name));
        fprintf(f, ", %s, SPR(%d, %d, %d), %s, ", CLASSES_C[cls], sheet, col, row,
                yes_no(&s, r, c_bl, "blocks") ? "E_BLOCKS" : "0");
        put_str(f, cell(r, c_desc));
        fprintf(f, ")\n");
    }
    if (e_n == 0 || strcmp(e_id[0], "player") != 0) err(s.path, 2, "the first entity must be 'player'");
    out_end(f);
}

/* ---- variants and spawns ------------------------------------------------ */
static void gen_variants(const char *in, const char *out)
{
    Sheet s = read_csv(in, "variants.csv");
    int c_kind = column(&s, "kind"), c_id = column(&s, "id"), c_sheet = column(&s, "sheet"), c_col = column(&s, "col"),
        c_row = column(&s, "row");
    FILE *f = out_begin(out, "variants.def");
    for (int i = 1; i < s.n; i++) {
        const Row *r = &s.rows[i];
        const char *kind = cell(r, c_kind), *id = cell(r, c_id);
        int terrain = strcmp(kind, "terrain") == 0;
        if (!terrain && strcmp(kind, "entity") != 0) { err(s.path, r->line, "kind must be terrain or entity"); continue; }
        if (terrain ? terrain_index(id) < 0 : entity_index(id) < 0) { err(s.path, r->line, "unknown %s '%s'", kind, id); continue; }
        char up[64];
        upper(id, up);
        fprintf(f, "%s(%s, SPR(%d, %d, %d))\n", terrain ? "VARIANT" : "ENTITY_VARIANT", up, to_int(&s, r, c_sheet, "sheet", 0, 3),
                to_int(&s, r, c_col, "col", 0, 99), to_int(&s, r, c_row, "row", 0, 99));
    }
    out_end(f);
}

static void gen_spawns(const char *in, const char *out)
{
    Sheet s = read_csv(in, "spawns.csv");
    int c_e = column(&s, "entity"), c_lv = column(&s, "level"), c_rad = column(&s, "radius"), c_req = column(&s, "requires"),
        c_on = column(&s, "on"), c_ch = column(&s, "chance"), c_sp = column(&s, "spacing"), c_max = column(&s, "max");
    FILE *f = out_begin(out, "spawns.def");
    fprintf(f, "/* SPAWN(ENTITY, level, radius, \"requires\", \"on\", chance, spacing, max) */\n");
    for (int i = 1; i < s.n; i++) {
        const Row *r = &s.rows[i];
        const char *id = cell(r, c_e);
        if (entity_index(id) < 0) { err(s.path, r->line, "unknown entity '%s'", id); continue; }
        char *end;
        double ch = strtod(cell(r, c_ch), &end);
        if (*end || ch < 0 || ch > 1) err(s.path, r->line, "chance must be a number 0..1");
        char up[64];
        upper(id, up);
        fprintf(f, "SPAWN(%s, %d, %d, ", up, to_int(&s, r, c_lv, "level", 1, 9), to_int(&s, r, c_rad, "radius", 0, 49));
        put_str(f, cell(r, c_req));
        fprintf(f, ", ");
        put_str(f, cell(r, c_on));
        fprintf(f, ", %gf, %d, %d)\n", ch, to_int(&s, r, c_sp, "spacing", 0, 49), to_int(&s, r, c_max, "max", 0, 999));
    }
    out_end(f);
}

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: csv2def <registry dir> <output dir>\n"); return 2; }
    gen_terrain(argv[1], argv[2]);
    gen_entities(argv[1], argv[2]);
    gen_variants(argv[1], argv[2]);
    gen_spawns(argv[1], argv[2]);
    if (g_errors) fprintf(stderr, "csv2def: %d problem(s) in %s\n", g_errors, argv[1]);
    return g_errors ? 1 : 0;
}
