/*
 * ecology.h — creature spawning from the environment, by trophic level.
 *
 * Rules live in data/registry/spawns.csv. `edit_populate` walks the trophic levels in
 * order (grazers/foragers first, then their predators, ...): for each rule it
 * visits tiles in a seeded random order and spawns the creature where the
 * surrounding terrain and already-present creatures satisfy the rule.
 * Like the other editing tools it is deterministic for a given seed and is
 * exposed to the command language (`populate`) for the narrative director.
 */
#ifndef WORLD_ECOLOGY_H
#define WORLD_ECOLOGY_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "region.h"
#include "region_edit.h"

#define SPAWN_MAX_CONDS 6
#define SPAWN_MAX_NAMES 6
#define SPAWN_MAX_ON 8

typedef struct {
    int n;
    int ids[SPAWN_MAX_NAMES];
    bool is_entity[SPAWN_MAX_NAMES];
    bool at_most;   /* false: count >= value, true: count <= value */
    int value;
} SpawnCond;

typedef struct {
    int entity;             /* EntityTypeId */
    int level;              /* trophic level, 1 = lowest */
    int radius;
    const char *requires;   /* source text (also shown to users / the LLM) */
    const char *on;
    float chance;
    int spacing;
    int max;
    /* compiled */
    int n_conds;
    SpawnCond conds[SPAWN_MAX_CONDS];
    int n_on;
    int on_ids[SPAWN_MAX_ON];
} SpawnRule;

extern SpawnRule SPAWN_RULES[];
extern const int SPAWN_RULE_COUNT;

/* Compile/validate the rule strings (idempotent). False + err on a bad name. */
bool ecology_init(char *err, size_t errcap);
/* Index of the rule that spawns this entity type, or -1. */
int ecology_rule_for(int entity);

typedef struct {
    uint32_t seed;
    float density;      /* multiplies every rule's chance (1 = as defined) */
    uint32_t enabled;   /* bit i = SPAWN_RULES[i] enabled */
    bool keep;          /* keep existing creatures (default: re-roll them) */
} PopulateParams;

void populate_params_default(PopulateParams *pp);

/* Spawn creatures into the region. Unless pp->keep, first removes every
 * creature whose type has a spawn rule (enabled or not — disabling a rule
 * makes that creature disappear on re-roll); creatures without rules, NPCs,
 * features and items are untouched. spawned (may be NULL) receives the
 * number placed per rule. */
EditResult edit_populate(Region *r, const PopulateParams *pp, int *spawned);

/* Append  ,"spawn_rules": [...]  to a JSON legend / a text section. */
void ecology_write_legend(FILE *f, bool json);

#endif
