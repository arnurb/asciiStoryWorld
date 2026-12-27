#include "util.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool str_copy(char *dst, size_t cap, const char *src)
{
    if (cap == 0) return false;
    if (!src) src = "";
    size_t n = strlen(src);
    bool ok = n < cap;
    if (!ok) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
    return ok;
}

char *str_trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    return s;
}

char *file_read_all(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long len = ftell(f);
    if (len < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)len + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)len, f);
    fclose(f);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

bool set_err(char *err, size_t errcap, const char *fmt, ...)
{
    if (err && errcap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, errcap, fmt, ap);
        va_end(ap);
    }
    return false;
}

bool is_md_fence(const char *line)
{
    while (*line == ' ') line++;
    if (strncmp(line, "```", 3) != 0) return false;
    line += 3;
    int n = 0;
    for (; *line && !isspace((unsigned char)*line); line++, n++)
        if (!isalnum((unsigned char)*line) && *line != '-' && *line != '_') return false;
    return n <= 20;
}

char *str_tok(char *s, const char *delim, char **save)
{
    char *p = s ? s : *save;
    if (!p) return NULL;
    p += strspn(p, delim);
    if (!*p) { *save = NULL; return NULL; }
    char *end = p + strcspn(p, delim);
    if (*end) { *end = '\0'; *save = end + 1; }
    else *save = NULL;
    return p;
}
