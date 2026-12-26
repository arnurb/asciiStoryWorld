#include "props.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

bool tok_next(const char **cursor, char *out, size_t cap)
{
    const char *p = *cursor;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) { *cursor = p; return false; }

    size_t n = 0;
    bool in_quote = false;
    while (*p) {
        char c = *p;
        if (!in_quote && isspace((unsigned char)c)) break;
        if (c == '"') { in_quote = !in_quote; p++; continue; }
        if (in_quote && c == '\\' && (p[1] == '"' || p[1] == '\\')) { c = p[1]; p++; }
        if (n + 1 < cap) out[n++] = c;
        p++;
    }
    if (cap) out[n] = '\0';
    *cursor = p;
    return true;
}

char *tok_split_kv(char *token)
{
    char *eq = strchr(token, '=');
    if (!eq) return NULL;
    *eq = '\0';
    return eq + 1;
}

bool prop_iter(const char **cursor, char *key, size_t kcap, char *val, size_t vcap)
{
    char tok[1024];
    while (tok_next(cursor, tok, sizeof tok)) {
        char *v = tok_split_kv(tok);
        if (!v) continue; /* ignore malformed */
        snprintf(key, kcap, "%s", tok);
        snprintf(val, vcap, "%s", v);
        return true;
    }
    return false;
}

bool prop_get(const char *props, const char *key, char *out, size_t cap)
{
    const char *cur = props;
    char k[64], v[1024];
    while (prop_iter(&cur, k, sizeof k, v, sizeof v)) {
        if (strcmp(k, key) == 0) {
            snprintf(out, cap, "%s", v);
            return true;
        }
    }
    return false;
}

bool prop_quote(char *out, size_t cap, const char *value)
{
    size_t n = strlen(out);
    if (n + 1 >= cap) return false;
    out[n++] = '"';
    for (const char *p = value; *p; p++) {
        if (*p == '"' || *p == '\\') {
            if (n + 1 >= cap) return false;
            out[n++] = '\\';
        }
        if (*p == '\n' || *p == '\r') { /* keep props single-line */
            if (n + 1 >= cap) return false;
            out[n++] = ' ';
            continue;
        }
        if (n + 1 >= cap) return false;
        out[n++] = *p;
    }
    if (n + 2 > cap) return false;
    out[n++] = '"';
    out[n] = '\0';
    return true;
}

bool prop_set(char *props, size_t cap, const char *key, const char *value)
{
    char rebuilt[2048] = "";
    const char *cur = props;
    char k[64], v[1024];
    bool replaced = false;

    while (prop_iter(&cur, k, sizeof k, v, sizeof v)) {
        const char *use = v;
        if (strcmp(k, key) == 0) {
            replaced = true;
            if (!value || !*value) continue; /* removal */
            use = value;
        }
        size_t n = strlen(rebuilt);
        snprintf(rebuilt + n, sizeof rebuilt - n, "%s%s=", n ? " " : "", k);
        if (!prop_quote(rebuilt, sizeof rebuilt, use)) return false;
    }
    if (!replaced && value && *value) {
        size_t n = strlen(rebuilt);
        snprintf(rebuilt + n, sizeof rebuilt - n, "%s%s=", n ? " " : "", key);
        if (!prop_quote(rebuilt, sizeof rebuilt, value)) return false;
    }
    if (strlen(rebuilt) + 1 > cap) return false;
    strcpy(props, rebuilt);
    return true;
}
