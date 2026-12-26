/*
 * props.h — tiny key="value" property strings and a shared tokenizer.
 *
 * Entity properties are stored as a single string:   name="Old Gardener" tag="opp3"
 * Values are always written quoted; \" and \\ are the only escapes.
 * The same tokenizer is used by the region document parser and the edit
 * command language, so quoting rules are identical everywhere.
 */
#ifndef CORE_PROPS_H
#define CORE_PROPS_H

#include <stdbool.h>
#include <stddef.h>

/* Read the next whitespace-separated token from *cursor into out.
 * Handles "quoted strings" and key="quoted value" forms (quotes removed,
 * escapes resolved). Returns false when no more tokens. */
bool tok_next(const char **cursor, char *out, size_t cap);

/* Split "key=value" token in place: returns pointer to value (or NULL if no '='),
 * and terminates key. */
char *tok_split_kv(char *token);

/* Get a property value. Returns false if absent. */
bool prop_get(const char *props, const char *key, char *out, size_t cap);

/* Set (or replace) a property. An empty value removes the key.
 * Returns false if the result would not fit in cap. */
bool prop_set(char *props, size_t cap, const char *key, const char *value);

/* Iterate properties: call with *cursor = props initially. */
bool prop_iter(const char **cursor, char *key, size_t kcap, char *val, size_t vcap);

/* Append value to out with quotes + escapes. */
bool prop_quote(char *out, size_t cap, const char *value);

#endif
