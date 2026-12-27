/* util.h — small portable helpers (C11, no POSIX). */
#ifndef CORE_UTIL_H
#define CORE_UTIL_H

#include <stddef.h>
#include <stdbool.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

/* Bounded copy that always NUL-terminates. Returns false if truncated. */
bool str_copy(char *dst, size_t cap, const char *src);

/* Trim leading/trailing whitespace in place; returns pointer into s. */
char *str_trim(char *s);

/* Read an entire file into a malloc'd NUL-terminated buffer (caller frees).
 * Returns NULL on failure. */
char *file_read_all(const char *path, size_t *out_len);

/* Report a formatted error into err (may be NULL). Always returns false. */
bool set_err(char *err, size_t errcap, const char *fmt, ...);

/* Reentrant strtok (C11 has no strtok_r): splits s in place. */
char *str_tok(char *s, const char *delim, char **save);

/* True for a markdown code-fence line such as ``` or ```text. */
bool is_md_fence(const char *line);

#endif
