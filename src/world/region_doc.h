/*
 * region_doc.h — the plain-text REGION document.
 *
 * One format for three jobs: save files, hand-authored levels, and narrative
 * director / LLM output. Spec: docs/REGION_FORMAT.md.
 */
#ifndef WORLD_REGION_DOC_H
#define WORLD_REGION_DOC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "region.h"

typedef struct {
    int unknown_glyphs;      /* grid chars not in the registry (replaced by ground) */
    int grid_entities;       /* entities created from glyphs in the grid */
    int bad_entity_lines;    /* entity lines that could not be parsed */
    int dropped_entities;    /* over REGION_MAX_ENTITIES */
    int invalid_features;    /* cover/features removed because what's below disallows them */
    char first_warning[160];
} RegionDocReport;

/* Parse a REGION document. Lenient: recoverable problems are counted in
 * report (may be NULL); returns false only for unusable input. */
bool region_doc_parse(Region *r, const char *text, RegionDocReport *report, char *err, size_t errcap);
bool region_doc_load(Region *r, const char *path, RegionDocReport *report, char *err, size_t errcap);

/* Write a canonical document (terrain-only grid + explicit entity list). */
void region_doc_write(const Region *r, FILE *f);
bool region_doc_save(const Region *r, const char *path, char *err, size_t errcap);

/* Write the combined ASCII view (entities overlaid on terrain, '@' at spawn),
 * the form most useful to show an LLM. */
void region_write_ascii(const Region *r, FILE *f, bool show_spawn);

#endif
