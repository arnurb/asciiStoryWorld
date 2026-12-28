#include "registry.h"

#include <string.h>

#include "../core/util.h"
#include "ecology.h"

#define ON(b) (1u << TER_##b)
#define ON_LAND_BASE (ON(DIRT) | ON(SAND) | ON(STONE) | ON(ICE) | ON(MUD))
#define ON_GROUND (ON(DIRT) | ON(SAND) | ON(STONE) | ON(MUD) | ON(GRASS) | ON(SNOW) | ON(GRAVEL) | ON(MOSS))
#define ON_LAND_SURFACE (ON_LAND_BASE | ON(GRASS) | ON(SNOW) | ON(GRAVEL) | ON(MOSS) | ON(SOIL) | ON(FLOOR) | \
                         ON(COBBLE) | ON(TILEFLR) | ON(CARPET) | ON(BRICKFLR) | ON(TILES) | ON(SANDFLR) | \
                         ON(STRAW) | ON(ASH))

const TerrainDef TERRAIN_DEFS[TER_COUNT] = {
#define BASE(id, g, sub, s, n, spr, R, G, B, f, d) { g, sub, s, n, LAYER_BASE, spr, { R, G, B, 255 }, 0, f, d },
#define COVER(id, ...)
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
#define BASE(id, ...)
#define COVER(id, g, sub, s, n, spr, R, G, B, A, on, f, d) { g, sub, s, n, LAYER_COVER, spr, { R, G, B, A }, on, f, d },
#define FEATURE(id, ...)
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
#define BASE(id, ...)
#define COVER(id, ...)
#define FEATURE(id, g, sub, s, n, spr, R, G, B, A, on, f, d) { g, sub, s, n, LAYER_FEATURE, spr, { R, G, B, A }, on, f, d },
#include "terrain.def"
#undef BASE
#undef COVER
#undef FEATURE
};

_Static_assert(TER_COUNT < TERRAIN_NONE, "too many terrain types for uint8 storage");
_Static_assert(TER_COVER_END <= 32, "allowed_on bitmask holds at most 32 base+cover types");

typedef struct { int t; Spr spr; } VariantRow;
static const VariantRow VARIANT_ROWS[] = {
#define VARIANT(id, spr) { TER_##id, spr },
#define ENTITY_VARIANT(id, spr)
#include "variants.def"
#undef VARIANT
#undef ENTITY_VARIANT
};
static const VariantRow ENTITY_VARIANT_ROWS[] = {
#define VARIANT(id, spr)
#define ENTITY_VARIANT(id, spr) { ENT_##id, spr },
#include "variants.def"
#undef VARIANT
#undef ENTITY_VARIANT
};

Spr entity_sprite_at(int e, int x, int y)
{
    static Spr table[ENT_COUNT][6];
    static int count[ENT_COUNT];
    static bool built = false;
    if (!built) {
        for (size_t i = 0; i < sizeof ENTITY_VARIANT_ROWS / sizeof ENTITY_VARIANT_ROWS[0]; i++) {
            int id = ENTITY_VARIANT_ROWS[i].t;
            if (count[id] < 6) table[id][count[id]++] = ENTITY_VARIANT_ROWS[i].spr;
        }
        built = true;
    }
    if (e < 0 || e >= ENT_COUNT || count[e] == 0) return ENTITY_DEFS[e].spr;
    unsigned k = tile_hash(x, y, 1000u + (unsigned)e) % (unsigned)(count[e] + 1);
    return k == 0 ? ENTITY_DEFS[e].spr : table[e][k - 1];
}

int terrain_variants(int t, const Spr **out)
{
    static Spr table[TER_COUNT][8];
    static int count[TER_COUNT];
    static bool built = false;
    if (!built) {
        for (size_t i = 0; i < sizeof VARIANT_ROWS / sizeof VARIANT_ROWS[0]; i++) {
            int id = VARIANT_ROWS[i].t;
            if (count[id] < 8) table[id][count[id]++] = VARIANT_ROWS[i].spr;
        }
        built = true;
    }
    if (t < 0 || t >= TER_COUNT) { *out = NULL; return 0; }
    *out = table[t];
    return count[t];
}

unsigned tile_hash(int x, int y, unsigned salt)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

Spr terrain_sprite_at(int t, int x, int y)
{
    const Spr *v;
    int n = terrain_variants(t, &v);
    if (n == 0) return TERRAIN_DEFS[t].spr;
    unsigned k = tile_hash(x, y, (unsigned)t) % (unsigned)(n + 1);
    return k == 0 ? TERRAIN_DEFS[t].spr : v[k - 1];
}

int terrain_layer(int t)
{
    if (terrain_is_base(t)) return LAYER_BASE;
    if (terrain_is_cover(t)) return LAYER_COVER;
    if (terrain_is_feature(t)) return LAYER_FEATURE;
    return -1;
}

const char *terrain_layer_name(int layer)
{
    static const char *names[] = { "base", "cover", "feature" };
    return layer >= 0 && layer < LAYER_TERRAIN_COUNT ? names[layer] : "?";
}

bool terrain_cover_allowed(int cover, int base)
{
    if (!terrain_is_cover(cover)) return true;
    return terrain_is_base(base) && (TERRAIN_DEFS[cover].allowed & (1u << base));
}

bool terrain_feature_allowed(int feature, int base, int cover)
{
    if (!terrain_is_feature(feature)) return true;
    unsigned m = TERRAIN_DEFS[feature].allowed;
    if (!terrain_is_base(base) || !(m & (1u << base))) return false;
    return !terrain_is_cover(cover) || (m & (1u << cover));
}

void terrain_allowed_str(int t, char *out, size_t cap)
{
    size_t n = 0;
    if (cap) out[0] = '\0';
    if (!terrain_is_cover(t) && !terrain_is_feature(t)) { snprintf(out, cap, "anything"); return; }
    for (int b = 0; b < TER_COVER_END; b++) {
        if (!(TERRAIN_DEFS[t].allowed & (1u << b))) continue;
        int w = snprintf(out + n, cap > n ? cap - n : 0, "%s%s", n ? ", " : "", TERRAIN_DEFS[b].id);
        if (w > 0) n += (size_t)w;
        if (n >= cap) break;
    }
}

bool terrain_stack_walkable(int base, int cover, int feature)
{
    bool ok = terrain_is_base(base) && (TERRAIN_DEFS[base].flags & T_WALK);
    if (terrain_is_cover(cover)) {
        unsigned cf = TERRAIN_DEFS[cover].flags;
        ok = (cf & T_SPAN) ? true : ok && (cf & T_WALK);
    }
    if (terrain_is_feature(feature)) {
        unsigned ff = TERRAIN_DEFS[feature].flags;
        ok = (ff & T_SPAN) ? true : ok && (ff & T_WALK);
    }
    return ok;
}

bool terrain_stack_opaque(int base, int cover, int feature)
{
    int ids[3] = { base, cover, feature };
    for (int i = 0; i < 3; i++)
        if (ids[i] >= 0 && ids[i] < TER_COUNT && (TERRAIN_DEFS[ids[i]].flags & T_OPAQUE)) return true;
    return false;
}

const EntityDef ENTITY_DEFS[ENT_COUNT] = {
#define ENTITY(id, g, s, n, cls, spr, f, d) { g, s, n, cls, spr, f, d },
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

int terrain_from_class(char glyph, char sub)
{
    for (int i = 0; i < TER_COUNT; i++)
        if (TERRAIN_DEFS[i].glyph == glyph && TERRAIN_DEFS[i].sub == sub) return i;
    return -1;
}

bool terrain_is_class_default(int t)
{
    return t >= 0 && t < TER_COUNT && terrain_from_glyph(TERRAIN_DEFS[t].glyph) == t;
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
    if (strcmp(s, "none") == 0) return TERRAIN_NONE;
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
        if (TERRAIN_DEFS[i].sub < 'a' || TERRAIN_DEFS[i].sub > 'z')
            return set_err(err, errcap, "terrain '%s' needs a lowercase sub letter", TERRAIN_DEFS[i].id);
        for (int j = i + 1; j < TER_COUNT; j++) {
            if (TERRAIN_DEFS[j].glyph == g) {
                const unsigned same = T_WALK | T_SPAN;
                if (TERRAIN_DEFS[j].sub == TERRAIN_DEFS[i].sub)
                    return set_err(err, errcap, "terrain class '%c': %s and %s share sub letter '%c'", g,
                                   TERRAIN_DEFS[i].id, TERRAIN_DEFS[j].id, TERRAIN_DEFS[i].sub);
                if (TERRAIN_DEFS[j].layer != TERRAIN_DEFS[i].layer)
                    return set_err(err, errcap, "terrain class '%c' mixes layers (%s, %s)", g,
                                   TERRAIN_DEFS[i].id, TERRAIN_DEFS[j].id);
                if ((TERRAIN_DEFS[j].flags & same) != (TERRAIN_DEFS[i].flags & same))
                    return set_err(err, errcap, "terrain class '%c' mixes walkability (%s, %s)", g,
                                   TERRAIN_DEFS[i].id, TERRAIN_DEFS[j].id);
            }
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
    return ecology_init(err, errcap); /* spawn rules reference terrain/entity names */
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
                   "Each tile stacks: one BASE (ground), at most one COVER lying on it (grass, snow, floor...), "
                   "and at most one FEATURE standing on the surface (cover if present, else base). "
                   "A cover's allowed_on lists bases; a feature's allowed_on lists surfaces. "
                   "A tile is walkable if every layer present is walkable, or a feature spans water (bridge). "
                   "Entities are a separate layer above terrain.\",\n");
        fprintf(f, "  \"terrain\": [\n");
        for (int i = 0; i < TER_COUNT; i++) {
            const TerrainDef *t = &TERRAIN_DEFS[i];
            char g[2] = { t->glyph, 0 };
            char sb[2] = { t->sub, 0 };
            fprintf(f, "    {\"glyph\": ");
            json_str(f, g);
            fprintf(f, ", \"sub\": ");
            json_str(f, sb);
            fprintf(f, ", \"default_for_glyph\": %s, \"id\": ", terrain_is_class_default(i) ? "true" : "false");
            json_str(f, t->id);
            fprintf(f, ", \"name\": ");
            json_str(f, t->name);
            fprintf(f, ", \"layer\": \"%s\", \"walkable\": %s, \"spans_water\": %s, \"blocks_sight\": %s, "
                       "\"water\": %s, \"hazard\": %s, \"door\": %s, \"description\": ",
                    terrain_layer_name(t->layer),
                    (t->flags & T_WALK) ? "true" : "false", (t->flags & T_SPAN) ? "true" : "false",
                    (t->flags & T_OPAQUE) ? "true" : "false", (t->flags & T_WATER) ? "true" : "false",
                    (t->flags & T_HAZARD) ? "true" : "false", (t->flags & T_DOOR) ? "true" : "false");
            json_str(f, t->desc);
            if (t->layer != LAYER_BASE) {
                fprintf(f, ", \"allowed_on\": [");
                bool first = true;
                for (int b = 0; b < TER_COVER_END; b++)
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
        fprintf(f, "  ],\n");
        ecology_write_legend(f, true);
        fprintf(f, "}\n");
        return;
    }

    fprintf(f, "Each tile = one BASE + optional COVER on the base + optional FEATURE on the surface\n"
               "(surface = cover if present, else base) + optional ENTITY.\n"
               "Walkable if every layer present is walkable, or a feature spans water (S).\n");
    fprintf(f, "Terrain glyphs name a CLASS (same layer and walkability); the letter after it names the\n"
               "type within the class (stored in cover_types: / feature_types:). * = class default.\n");
    for (int i = 0; i < TER_COUNT; i++) {
        if (!terrain_is_class_default(i)) continue; /* print each class once, members together */
        if (i == 0) fprintf(f, "BASE TERRAIN (W=walkable)\n");
        if (terrain_is_cover(i) && !terrain_is_cover(i - 1)) fprintf(f, "COVER (lies on a base; W=walkable)\n");
        if (terrain_is_feature(i) && !terrain_is_feature(i - 1))
            fprintf(f, "FEATURES (stand on the surface; W=walkable, S=spans water, O=blocks sight)\n");
        for (int j = i; j < TER_COUNT; j++) {
            const TerrainDef *t = &TERRAIN_DEFS[j];
            if (t->glyph != TERRAIN_DEFS[i].glyph) continue;
            char on[128] = "";
            if (t->layer != LAYER_BASE) {
                char lst[112];
                terrain_allowed_str(j, lst, sizeof lst);
                snprintf(on, sizeof on, "  [on: %s]", lst);
            }
            fprintf(f, "  %c %c%c %-16s %c%c%c  %s%s\n", j == i ? t->glyph : ' ', t->sub, j == i ? '*' : ' ', t->id,
                    (t->flags & T_WALK) ? 'W' : '-', (t->flags & T_SPAN) ? 'S' : '-', (t->flags & T_OPAQUE) ? 'O' : '-',
                    t->desc, on);
        }
    }
    fprintf(f, "ENTITIES (glyph = class; several types may share a glyph, * = default type for that glyph)\n");
    for (int i = 0; i < ENT_COUNT; i++) {
        const EntityDef *e = &ENTITY_DEFS[i];
        fprintf(f, "  %c  %-13s %-8s %c%s  %s\n", e->glyph, e->id, entity_class_name(e->cls),
                entity_from_glyph(e->glyph) == i ? '*' : ' ', (e->flags & E_BLOCKS) ? " blocks" : "       ", e->desc);
    }
    ecology_write_legend(f, false);
}
