#include "ecology.h"

#include <stdlib.h>
#include <string.h>

#include "../core/noise.h"
#include "../core/util.h"
#include "registry.h"

SpawnRule SPAWN_RULES[] = {
#define SPAWN(ent, lvl, rad, req, on, ch, sp, mx) { ENT_##ent, lvl, rad, req, on, ch, sp, mx, 0, { { 0 } }, 0, { 0 } },
#include "spawns.def"
#undef SPAWN
};
const int SPAWN_RULE_COUNT = (int)(sizeof SPAWN_RULES / sizeof SPAWN_RULES[0]);
_Static_assert(sizeof SPAWN_RULES / sizeof SPAWN_RULES[0] <= 32, "enabled mask holds 32 rules");

static bool g_compiled = false;

#define IMAX(a, b) ((a) > (b) ? (a) : (b))
#define IMIN(a, b) ((a) < (b) ? (a) : (b))

/* Parse "a|b|c" into ids. Terrain ids first, then entity ids. */
static bool parse_names(const char *src, int *ids, bool *is_entity, int max, int *n, bool allow_entities, char *err,
                        size_t errcap)
{
    char buf[128];
    str_copy(buf, sizeof buf, src);
    *n = 0;
    for (char *save = NULL, *tok = str_tok(buf, "|", &save); tok; tok = str_tok(NULL, "|", &save)) {
        if (*n >= max) return set_err(err, errcap, "too many names in '%s'", src);
        int t = terrain_from_id(tok);
        if (t >= 0) { ids[*n] = t; if (is_entity) is_entity[*n] = false; (*n)++; continue; }
        int e = allow_entities ? entity_from_id(tok) : -1;
        if (e >= 0) { ids[*n] = e; if (is_entity) is_entity[*n] = true; (*n)++; continue; }
        return set_err(err, errcap, "unknown name '%s'", tok);
    }
    return *n > 0 ? true : set_err(err, errcap, "empty name list");
}

bool ecology_init(char *err, size_t errcap)
{
    if (g_compiled) return true;
    for (int i = 0; i < SPAWN_RULE_COUNT; i++) {
        SpawnRule *r = &SPAWN_RULES[i];
        const char *who = ENTITY_DEFS[r->entity].id;
        char buf[256], e2[128];
        str_copy(buf, sizeof buf, r->requires);
        r->n_conds = 0;
        for (char *save = NULL, *tok = str_tok(buf, " ", &save); tok; tok = str_tok(NULL, " ", &save)) {
            if (r->n_conds >= SPAWN_MAX_CONDS) return set_err(err, errcap, "spawn rule %s: too many conditions", who);
            SpawnCond *c = &r->conds[r->n_conds];
            char *op = strstr(tok, ">=");
            c->at_most = false;
            if (!op) { op = strstr(tok, "<="); c->at_most = true; }
            if (!op) return set_err(err, errcap, "spawn rule %s: condition '%s' needs >= or <=", who, tok);
            *op = '\0';
            c->value = atoi(op + 2);
            if (!parse_names(tok, c->ids, c->is_entity, SPAWN_MAX_NAMES, &c->n, true, e2, sizeof e2))
                return set_err(err, errcap, "spawn rule %s: %s", who, e2);
            r->n_conds++;
        }
        if (!parse_names(r->on, r->on_ids, NULL, SPAWN_MAX_ON, &r->n_on, false, e2, sizeof e2))
            return set_err(err, errcap, "spawn rule %s 'on': %s", who, e2);
        for (int j = 0; j < i; j++)
            if (SPAWN_RULES[j].entity == r->entity) return set_err(err, errcap, "two spawn rules for %s", who);
    }
    g_compiled = true;
    return true;
}

int ecology_rule_for(int entity)
{
    for (int i = 0; i < SPAWN_RULE_COUNT; i++)
        if (SPAWN_RULES[i].entity == entity) return i;
    return -1;
}

void populate_params_default(PopulateParams *pp)
{
    pp->seed = 1;
    pp->density = 1.0f;
    pp->enabled = SPAWN_RULE_COUNT >= 32 ? 0xFFFFFFFFu : ((1u << SPAWN_RULE_COUNT) - 1u);
    pp->keep = false;
}

/* Summed-area table per terrain type: tiles where ANY layer has that type. */
static int g_sat[TER_COUNT][REGION_H + 1][REGION_W + 1];

static void build_sat(const Region *r)
{
    memset(g_sat, 0, sizeof g_sat);
    for (int y = 0; y < REGION_H; y++)
        for (int x = 0; x < REGION_W; x++) {
            int layers[3] = { r->base[y][x], r->cover[y][x], r->feature[y][x] };
            for (int t = 0; t < TER_COUNT; t++) {
                int here = (layers[0] == t || layers[1] == t || layers[2] == t) ? 1 : 0;
                g_sat[t][y + 1][x + 1] = here + g_sat[t][y][x + 1] + g_sat[t][y + 1][x] - g_sat[t][y][x];
            }
        }
}

static int terrain_count(int t, int cx, int cy, int radius)
{
    int x0 = IMAX(cx - radius, 0), y0 = IMAX(cy - radius, 0);
    int x1 = IMIN(cx + radius, REGION_W - 1), y1 = IMIN(cy + radius, REGION_H - 1);
    return g_sat[t][y1 + 1][x1 + 1] - g_sat[t][y0][x1 + 1] - g_sat[t][y1 + 1][x0] + g_sat[t][y0][x0];
}

static int entity_count(const Region *r, int type, int cx, int cy, int radius)
{
    int n = 0;
    for (int i = 0; i < r->n_entities; i++) {
        const Entity *e = &r->entities[i];
        if (e->type == type && abs(e->x - cx) <= radius && abs(e->y - cy) <= radius) n++;
    }
    return n;
}

static bool rule_fits(const Region *r, const SpawnRule *rule, int x, int y)
{
    /* standing tile */
    bool on = false;
    for (int i = 0; i < rule->n_on && !on; i++) {
        int t = rule->on_ids[i];
        on = r->base[y][x] == t || r->cover[y][x] == t || r->feature[y][x] == t;
    }
    if (!on || !region_passable(r, x, y) || region_entity_at(r, x, y) >= 0) return false;
    if (x == r->spawn_x && y == r->spawn_y) return false;
    if (entity_count(r, rule->entity, x, y, rule->spacing) > 0) return false;
    for (int c = 0; c < rule->n_conds; c++) {
        const SpawnCond *cd = &rule->conds[c];
        int n = 0;
        for (int k = 0; k < cd->n; k++)
            n += cd->is_entity[k] ? entity_count(r, cd->ids[k], x, y, rule->radius) : terrain_count(cd->ids[k], x, y, rule->radius);
        if (cd->at_most ? n > cd->value : n < cd->value) return false;
    }
    return true;
}

EditResult edit_populate(Region *r, const PopulateParams *pp, int *spawned)
{
    if (!ecology_init(NULL, 0)) return EDIT_ERR_BAD_ARG;
    if (spawned) memset(spawned, 0, sizeof(int) * (size_t)SPAWN_RULE_COUNT);

    if (!pp->keep) /* re-roll: remove every rule-governed creature */
        for (int i = r->n_entities - 1; i >= 0; i--)
            if (ecology_rule_for(r->entities[i].type) >= 0) edit_remove_entity_at(r, r->entities[i].x, r->entities[i].y);

    build_sat(r);
    static int order[REGION_W * REGION_H];
    uint32_t rng = pp->seed * 2654435761u + 12345u;
    int max_level = 0;
    for (int i = 0; i < SPAWN_RULE_COUNT; i++) max_level = SPAWN_RULES[i].level > max_level ? SPAWN_RULES[i].level : max_level;

    for (int level = 1; level <= max_level; level++) {
        for (int ri = 0; ri < SPAWN_RULE_COUNT; ri++) {
            const SpawnRule *rule = &SPAWN_RULES[ri];
            if (rule->level != level || !(pp->enabled & (1u << ri))) continue;
            int count = 0;
            for (int i = 0; i < r->n_entities; i++) count += r->entities[i].type == rule->entity;
            for (int i = 0; i < REGION_W * REGION_H; i++) order[i] = i;
            for (int i = REGION_W * REGION_H - 1; i > 0; i--) { /* seeded shuffle */
                int j = (int)(rng_next(&rng) % (uint32_t)(i + 1));
                int t = order[i]; order[i] = order[j]; order[j] = t;
            }
            float chance = rule->chance * (pp->density > 0 ? pp->density : 0);
            for (int i = 0; i < REGION_W * REGION_H && count < rule->max; i++) {
                int x = order[i] % REGION_W, y = order[i] / REGION_W;
                if (!rule_fits(r, rule, x, y)) continue;
                if ((float)(rng_next(&rng) % 100000u) / 100000.0f >= chance) continue;
                if (edit_place_entity(r, rule->entity, x, y, NULL) != EDIT_OK) return EDIT_ERR_FULL;
                count++;
                if (spawned) spawned[ri]++;
            }
        }
    }
    return EDIT_OK;
}

void ecology_write_legend(FILE *f, bool json)
{
    ecology_init(NULL, 0);
    if (!json) {
        fprintf(f, "CREATURE SPAWN RULES (trophic level order; counts within a square of the given radius)\n");
        for (int i = 0; i < SPAWN_RULE_COUNT; i++) {
            const SpawnRule *r = &SPAWN_RULES[i];
            fprintf(f, "  L%d %-6s r=%-2d requires: %s   on: %s\n", r->level, ENTITY_DEFS[r->entity].id, r->radius,
                    r->requires, r->on);
        }
        return;
    }
    fprintf(f, "  \"spawn_rules\": [\n");
    for (int i = 0; i < SPAWN_RULE_COUNT; i++) {
        const SpawnRule *r = &SPAWN_RULES[i];
        fprintf(f, "    {\"creature\": \"%s\", \"trophic_level\": %d, \"radius\": %d, \"requires\": \"%s\", \"on\": \"%s\", "
                   "\"chance\": %g, \"spacing\": %d, \"max\": %d}%s\n",
                ENTITY_DEFS[r->entity].id, r->level, r->radius, r->requires, r->on, r->chance, r->spacing, r->max,
                i + 1 < SPAWN_RULE_COUNT ? "," : "");
    }
    fprintf(f, "  ]\n");
}
