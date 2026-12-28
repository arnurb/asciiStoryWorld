/* fields.c — Noise fields, area filters, bands and scatter. */
#include "gen_internal.h"

static float g_field[GEN_MAX_FIELDS][REGION_H][REGION_W];
static char g_field_name[GEN_MAX_FIELDS][16];
static int g_n_fields = 0;

int gen_field_find(const char *name)
{
    for (int i = 0; i < g_n_fields; i++)
        if (strcmp(g_field_name[i], name) == 0) return i;
    return -1;
}

int gen_field(const char *name, float scale, int octaves, uint32_t seed)
{
    int f = gen_field_find(name);
    if (f < 0) {
        if (g_n_fields >= GEN_MAX_FIELDS) return -1;
        f = g_n_fields++;
        str_copy(g_field_name[f], sizeof g_field_name[f], name);
    }
    Perlin p;
    perlin_init(&p, seed);
    if (scale < 1) scale = 1;
    float lo = 1e9f, hi = -1e9f;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            float v = perlin_fbm(&p, (float)x / scale, (float)y / scale, octaves < 1 ? 1 : octaves, 0.5f);
            g_field[f][y][x] = v;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) g_field[f][y][x] = (g_field[f][y][x] - lo) / (hi - lo + 1e-6f);
    return f;
}

void gen_filter_init(GenFilter *f)
{
    memset(f, 0, sizeof *f);
    f->field = -1;
    f->lo = 0.0f;
    f->hi = 1.0f;
}

bool gen_filter_match(const Region *r, const GenFilter *f, int x, int y)
{
    if (!f) return true;
    if (f->shape == 1 && (x < f->x0 || x > f->x1 || y < f->y0 || y > f->y1)) return false;
    if (f->shape == 2 && (x - f->cx) * (x - f->cx) + (y - f->cy) * (y - f->cy) > f->r * f->r) return false;
    if (f->n_on) {
        bool ok = false;
        for (int i = 0; i < f->n_on && !ok; i++) {
            int t = f->on[i];
            ok = r->base[y][x] == t || r->cover[y][x] == t || r->feature[y][x] == t;
        }
        if (!ok) return false;
    }
    if (f->field >= 0) {
        float v = g_field[f->field][y][x];
        if (v < f->lo || v > f->hi) return false;
    }
    return true;
}

EditResult gen_bands(Region *r, int field, const float *th, const int *types, int n, const GenFilter *flt)
{
    if (field < 0 || field >= g_n_fields || n < 1) return EDIT_ERR_BAD_ARG;
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            if (!gen_filter_match(r, flt, x, y)) continue;
            float v = g_field[field][y][x];
            if (flt->fade > 0 && flt->shape != 0) {
                float d = 1e9f;
                if (flt->shape == 1) {
                    if (flt->x0 > 0) d = fminf(d, (float)(x - flt->x0));
                    if (flt->y0 > 0) d = fminf(d, (float)(y - flt->y0));
                    if (flt->x1 < REGION_W - 1) d = fminf(d, (float)(flt->x1 - x));
                    if (flt->y1 < REGION_H - 1) d = fminf(d, (float)(flt->y1 - y));
                } else {
                    d = (float)flt->r - hypotf((float)(x - flt->cx), (float)(y - flt->cy));
                }
                if (d < (float)flt->fade) v -= (1.0f - fmaxf(d, 0.0f) / (float)flt->fade) * 0.6f;
            }
            for (int i = 0; i < n; i++)
                if (v <= th[i] || i == n - 1) {
                    if (types[i] != GEN_KEEP) edit_put(r, x, y, types[i]);
                    break;
                }
        }
    return EDIT_OK;
}

EditResult gen_scatter(Region *r, int type, bool is_entity, float prob, const GenFilter *flt, int spacing, int max,
                       uint32_t seed, int *placed)
{
    uint32_t s = seed_init(seed);
    int n = 0;
    static int order[REGION_W * REGION_H];
    for (int i = 0; i < REGION_W * REGION_H; i++) order[i] = i;
    for (int i = REGION_W * REGION_H - 1; i > 0; i--) {
        int j = (int)(rng_next(&s) % (uint32_t)(i + 1));
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int k = 0; k < REGION_W * REGION_H && (max <= 0 || n < max); k++) {
        int x = order[k] % REGION_W, y = order[k] / REGION_W;
        if (!gen_filter_match(r, flt, x, y) || frand(&s) >= prob) continue;
        if (spacing > 0) { /* nothing of the same type within spacing (square) */
            bool near = false;
            for (int dy = -spacing; dy <= spacing && !near; dy++)
                for (int dx = -spacing; dx <= spacing && !near; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (!region_in_bounds(nx, ny) || (!dx && !dy)) continue;
                    if (is_entity) {
                        int e = region_entity_at(r, nx, ny);
                        near = e >= 0 && r->entities[e].type == type;
                    } else {
                        near = r->base[ny][nx] == type || r->cover[ny][nx] == type || r->feature[ny][nx] == type;
                    }
                }
            if (near) continue;
        }
        if (is_entity) {
            if (region_entity_at(r, x, y) >= 0 || !region_walkable(r, x, y)) continue;
            if (edit_place_entity(r, type, x, y, NULL) == EDIT_OK) n++;
        } else if (edit_put(r, x, y, type)) {
            n++;
        }
    }
    if (placed) *placed = n;
    return EDIT_OK;
}
