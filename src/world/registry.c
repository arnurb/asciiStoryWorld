#include "registry.h"

#include <string.h>

#include "../core/util.h"

#define ON(b) (1u << TER_##b)
#define ON_LAND (ON(DIRT) | ON(SAND) | ON(STONE) | ON(ICE) | ON(FLOOR))

const TerrainDef TERRAIN_DEFS[TER_COUNT] = {
#define BASE(id, g, s, n, c, r, R, G, B, f, d) { g, s, n, LAYER_BASE, c, r, { R, G, B, 255 }, 0, f, d },
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef FEATURE
#define BASE(id, ...)
#define FEATURE(id, g, s, n, c, r, R, G, B, A, on, f, d) { g, s, n, LAYER_FEATURE, c, r, { R, G, B, A }, on, f, d },
#include "terrain.def"
#undef BASE
#undef FEATURE
};

_Static_assert(TER_COUNT < FEATURE_NONE, "too many terrain types for uint8 storage");
_Static_assert(TER_BASE_END <= 32, "allowed_on bitmask holds at most 32 base types");

bool terrain_feature_allowed(int feature, int base)
{
    if (!terrain_is_feature(feature)) return true;
    return terrain_is_base(base) && (TERRAIN_DEFS[feature].allowed & (1u << base));
}

void terrain_allowed_str(int feature, char *out, size_t cap)
{
    size_t n = 0;
    if (cap) out[0] = '\0';
    if (!terrain_is_feature(feature)) { snprintf(out, cap, "any base"); return; }
    for (int b = 0; b < TER_BASE_COUNT; b++) {
        if (!(TERRAIN_DEFS[feature].allowed & (1u << b))) continue;
        int w = snprintf(out + n, cap > n ? cap - n : 0, "%s%s", n ? ", " : "", TERRAIN_DEFS[b].id);
        if (w > 0) n += (size_t)w;
        if (n >= cap) break;
    }
}

bool terrain_pair_walkable(int base, int feature)
{
    bool base_ok = terrain_is_base(base) && (TERRAIN_DEFS[base].flags & T_WALK);
    if (!terrain_is_feature(feature)) return base_ok;
    unsigned ff = TERRAIN_DEFS[feature].flags;
    if (ff & T_SPAN) return true;
    return base_ok && (ff & T_WALK);
}

bool terrain_pair_opaque(int base, int feature)
{
    if (terrain_is_base(base) && (TERRAIN_DEFS[base].flags & T_OPAQUE)) return true;
    return terrain_is_feature(feature) && (TERRAIN_DEFS[feature].flags & T_OPAQUE);
}

const EntityDef ENTITY_DEFS[ENT_COUNT] = {
#define ENTITY(id, g, s, n, cls, c, r, f, d) { g, s, n, cls, c, r, f, d },
#include "entities.def"
#undef ENTITY
};

static const char *CLASS_NAMES[EC_COUNT] = { "player", "npc", "creature", "feature", "item" };

const char *entity_class_name(EntityClass c)
{
    return (c >= 0 && c < EC_COUNT) ? CLASS_NAMES[c] : "?";
}

int terrain_from_glyph(char glyph)
{
    for (int i = 0; i < TER_COUNT; i++)
        if (TERRAIN_DEFS[i].glyph == glyph) return i;
    return -1;
}

int terrain_from_id(const char *id)
{
    for (int i = 0; i < TER_COUNT; i++)
        if (strcmp(TERRAIN_DEFS[i].id, id) == 0) return i;
    return -1;
}

int entity_from_glyph(char glyph)
{
    for (int i = 0; i < ENT_COUNT; i++)
        if (ENTITY_DEFS[i].glyph == glyph) return i;
    return -1;
}

int entity_from_id(const char *id)
{
    for (int i = 0; i < ENT_COUNT; i++)
        if (strcmp(ENTITY_DEFS[i].id, id) == 0) return i;
    return -1;
}

int terrain_parse(const char *s)
{
    if (!s || !*s) return -1;
    if (strcmp(s, "none") == 0) return FEATURE_NONE;
    if (s[1] == '\0') return terrain_from_glyph(s[0]);
    return terrain_from_id(s);
}

int entity_parse(const char *s)
{
    if (!s || !*s) return -1;
    if (s[1] == '\0') return entity_from_glyph(s[0]);
    return entity_from_id(s);
}

bool registry_check(char *err, size_t errcap)
{
    for (int i = 0; i < TER_COUNT; i++) {
        char g = TERRAIN_DEFS[i].glyph;
        if (g <= ' ' || g > '~' || g == '`')
            return set_err(err, errcap, "terrain '%s' has a forbidden glyph (non-printable, space or backtick)",
                           TERRAIN_DEFS[i].id);
        for (int j = i + 1; j < TER_COUNT; j++) {
            if (TERRAIN_DEFS[j].glyph == g)
                return set_err(err, errcap, "terrain glyph '%c' used by both %s and %s", g,
                               TERRAIN_DEFS[i].id, TERRAIN_DEFS[j].id);
            if (strcmp(TERRAIN_DEFS[i].id, TERRAIN_DEFS[j].id) == 0)
                return set_err(err, errcap, "duplicate terrain id %s", TERRAIN_DEFS[i].id);
        }
        if (entity_from_glyph(g) >= 0)
            return set_err(err, errcap, "glyph '%c' is both terrain (%s) and entity (%s)", g,
                           TERRAIN_DEFS[i].id, ENTITY_DEFS[entity_from_glyph(g)].id);
    }
    for (int i = 0; i < ENT_COUNT; i++) {
        char g = ENTITY_DEFS[i].glyph;
        if (g <= ' ' || g > '~' || g == '`')
            return set_err(err, errcap, "entity '%s' has a forbidden glyph (non-printable, space or backtick)",
                           ENTITY_DEFS[i].id);
        for (int j = i + 1; j < ENT_COUNT; j++) {
            if (strcmp(ENTITY_DEFS[i].id, ENTITY_DEFS[j].id) == 0)
                return set_err(err, errcap, "duplicate entity id %s", ENTITY_DEFS[i].id);
            if (ENTITY_DEFS[j].glyph == g && ENTITY_DEFS[j].cls != ENTITY_DEFS[i].cls)
                return set_err(err, errcap, "glyph '%c' shared across classes (%s, %s)", g,
                               ENTITY_DEFS[i].id, ENTITY_DEFS[j].id);
        }
        if (terrain_from_id(ENTITY_DEFS[i].id) >= 0)
            return set_err(err, errcap, "id '%s' is both terrain and entity", ENTITY_DEFS[i].id);
    }
    return true;
}

static void json_str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

void registry_write_legend(FILE *f, bool json)
{
    if (json) {
        fprintf(f, "{\n  \"rules\": \"Each tile has one BASE terrain and at most one FEATURE on top. "
                   "A feature may only sit on the bases listed in its allowed_on. "
                   "A tile is walkable if its base is walkable and its feature (if any) is walkable, "
                   "or if the feature spans water (bridge). Entities are a separate layer above terrain.\",\n");
        fprintf(f, "  \"terrain\": [\n");
        for (int i = 0; i < TER_COUNT; i++) {
            const TerrainDef *t = &TERRAIN_DEFS[i];
            char g[2] = { t->glyph, 0 };
            fprintf(f, "    {\"glyph\": ");
            json_str(f, g);
            fprintf(f, ", \"id\": ");
            json_str(f, t->id);
            fprintf(f, ", \"name\": ");
            json_str(f, t->name);
            fprintf(f, ", \"layer\": \"%s\", \"walkable\": %s, \"spans_water\": %s, \"blocks_sight\": %s, "
                       "\"water\": %s, \"hazard\": %s, \"door\": %s, \"description\": ",
                    t->layer == LAYER_BASE ? "base" : "feature",
                    (t->flags & T_WALK) ? "true" : "false", (t->flags & T_SPAN) ? "true" : "false",
                    (t->flags & T_OPAQUE) ? "true" : "false", (t->flags & T_WATER) ? "true" : "false",
                    (t->flags & T_HAZARD) ? "true" : "false", (t->flags & T_DOOR) ? "true" : "false");
            json_str(f, t->desc);
            if (t->layer == LAYER_FEATURE) {
                fprintf(f, ", \"allowed_on\": [");
                bool first = true;
                for (int b = 0; b < TER_BASE_COUNT; b++)
                    if (t->allowed & (1u << b)) { fprintf(f, "%s\"%s\"", first ? "" : ", ", TERRAIN_DEFS[b].id); first = false; }
                fprintf(f, "]");
            }
            fprintf(f, "}%s\n", i + 1 < TER_COUNT ? "," : "");
        }
        fprintf(f, "  ],\n  \"entities\": [\n");
        for (int i = 0; i < ENT_COUNT; i++) {
            const EntityDef *e = &ENTITY_DEFS[i];
            char g[2] = { e->glyph, 0 };
            fprintf(f, "    {\"glyph\": ");
            json_str(f, g);
            fprintf(f, ", \"type\": ");
            json_str(f, e->id);
            fprintf(f, ", \"name\": ");
            json_str(f, e->name);
            fprintf(f, ", \"class\": ");
            json_str(f, entity_class_name(e->cls));
            fprintf(f, ", \"blocks\": %s, \"default_for_glyph\": %s, \"description\": ",
                    (e->flags & E_BLOCKS) ? "true" : "false",
                    entity_from_glyph(e->glyph) == i ? "true" : "false");
            json_str(f, e->desc);
            fprintf(f, "}%s\n", i + 1 < ENT_COUNT ? "," : "");
        }
        fprintf(f, "  ]\n}\n");
        return;
    }

    fprintf(f, "Each tile = one BASE terrain + optional FEATURE on top + optional ENTITY.\n"
               "Walkable if base and feature are walkable, or the feature spans water (S).\n");
    for (int i = 0; i < TER_COUNT; i++) {
        const TerrainDef *t = &TERRAIN_DEFS[i];
        if (i == 0) fprintf(f, "BASE TERRAIN (W=walkable)\n");
        if (i == TER_BASE_COUNT) fprintf(f, "FEATURES (W=walkable on walkable base, S=spans water, O=blocks sight)\n");
        char on[128] = "";
        if (t->layer == LAYER_FEATURE) {
            char lst[112];
            terrain_allowed_str(i, lst, sizeof lst);
            snprintf(on, sizeof on, "  [on: %s]", lst);
        }
        fprintf(f, "  %c  %-12s %c%c%c  %s%s\n", t->glyph, t->id, (t->flags & T_WALK) ? 'W' : '-',
                (t->flags & T_SPAN) ? 'S' : '-', (t->flags & T_OPAQUE) ? 'O' : '-', t->desc, on);
    }
    fprintf(f, "ENTITIES (glyph = class; several types may share a glyph, * = default type for that glyph)\n");
    for (int i = 0; i < ENT_COUNT; i++) {
        const EntityDef *e = &ENTITY_DEFS[i];
        fprintf(f, "  %c  %-13s %-8s %c%s  %s\n", e->glyph, e->id, entity_class_name(e->cls),
                entity_from_glyph(e->glyph) == i ? '*' : ' ', (e->flags & E_BLOCKS) ? " blocks" : "       ", e->desc);
    }
}
