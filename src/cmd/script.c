/* script.c — the script language around commands: set, for/end loops, ${expr}. */
#include "cmd_internal.h"

/* ===================================================================== */
/* Script language: variables, loops, expressions.                       */
/*   set <name> <expr>                                                   */
/*   for <var> <from> <to> [step]   ...   end      (inclusive, nestable)  */
/*   ${expr} anywhere in a line is replaced by its value                  */
/*   expr: numbers, variables, + - * / % ( ), comparisons < > <= >= == != */
/*         rand(lo,hi) (integer, deterministic per script)                */

#define SCRIPT_MAX_LINES 4096
#define SCRIPT_MAX_VARS 64
typedef struct {
    char name[SCRIPT_MAX_VARS][24];
    double val[SCRIPT_MAX_VARS];
    int n;
    uint32_t rng;
    const char *err;
} ScriptEnv;

static double *var_ref(ScriptEnv *env, const char *name, bool create)
{
    for (int i = 0; i < env->n; i++)
        if (strcmp(env->name[i], name) == 0) return &env->val[i];
    if (!create || env->n >= SCRIPT_MAX_VARS) return NULL;
    str_copy(env->name[env->n], sizeof env->name[0], name);
    env->val[env->n] = 0;
    return &env->val[env->n++];
}

static double expr_cmp(ScriptEnv *env, const char **p);

static void skip_ws(const char **p) { while (**p == ' ' || **p == '\t') (*p)++; }

static double expr_atom(ScriptEnv *env, const char **p)
{
    skip_ws(p);
    if (**p == '(') {
        (*p)++;
        double v = expr_cmp(env, p);
        skip_ws(p);
        if (**p == ')') (*p)++; else env->err = "missing ')'";
        return v;
    }
    if (**p == '-') { (*p)++; return -expr_atom(env, p); }
    if ((**p >= '0' && **p <= '9') || **p == '.') {
        char *end;
        double v = strtod(*p, &end);
        *p = end;
        return v;
    }
    if ((**p >= 'a' && **p <= 'z') || (**p >= 'A' && **p <= 'Z') || **p == '_') {
        char name[24];
        int n = 0;
        while (((**p >= 'a' && **p <= 'z') || (**p >= 'A' && **p <= 'Z') || (**p >= '0' && **p <= '9') || **p == '_') && n < 23)
            name[n++] = *(*p)++;
        name[n] = '\0';
        skip_ws(p);
        if (strcmp(name, "rand") == 0 && **p == '(') {
            (*p)++;
            double lo = expr_cmp(env, p);
            skip_ws(p);
            if (**p == ',') (*p)++;
            double hi = expr_cmp(env, p);
            skip_ws(p);
            if (**p == ')') (*p)++;
            uint32_t x = env->rng ? env->rng : 0x12345u;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            env->rng = x;
            int ilo = (int)lo, ihi = (int)hi;
            return ihi <= ilo ? ilo : ilo + (int)(x % (uint32_t)(ihi - ilo + 1));
        }
        double *v = var_ref(env, name, false);
        if (!v) { env->err = "unknown variable"; return 0; }
        return *v;
    }
    env->err = "bad expression";
    return 0;
}

static double expr_mul(ScriptEnv *env, const char **p)
{
    double v = expr_atom(env, p);
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '*' && op != '/' && op != '%') return v;
        (*p)++;
        double w = expr_atom(env, p);
        if (op == '*') v *= w;
        else if (w == 0) { env->err = "division by zero"; return 0; }
        else if (op == '/') v /= w;
        else v = (double)((long)v % (long)w);
    }
}

static double expr_add(ScriptEnv *env, const char **p)
{
    double v = expr_mul(env, p);
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '+' && op != '-') return v;
        (*p)++;
        double w = expr_mul(env, p);
        v = op == '+' ? v + w : v - w;
    }
}

static double expr_cmp(ScriptEnv *env, const char **p)
{
    double v = expr_add(env, p);
    skip_ws(p);
    const char *q = *p;
    int op = 0;
    if (q[0] == '<' && q[1] == '=') op = 1; else if (q[0] == '>' && q[1] == '=') op = 2;
    else if (q[0] == '=' && q[1] == '=') op = 3; else if (q[0] == '!' && q[1] == '=') op = 4;
    else if (q[0] == '<') op = 5; else if (q[0] == '>') op = 6;
    if (!op) return v;
    *p += op <= 4 ? 2 : 1;
    double w = expr_add(env, p);
    switch (op) {
    case 1: return v <= w; case 2: return v >= w; case 3: return v == w; case 4: return v != w;
    case 5: return v < w; default: return v > w;
    }
}

static double eval(ScriptEnv *env, const char *text)
{
    const char *p = text;
    env->err = NULL;
    double v = expr_cmp(env, &p);
    skip_ws(&p);
    if (*p && !env->err) env->err = "unexpected text in expression";
    return v;
}

static void fmt_num(char *out, size_t cap, double v)
{
    if (v == (double)(long)v) snprintf(out, cap, "%ld", (long)v);
    else snprintf(out, cap, "%.3g", v);
}

/* Replace every ${expr} in line. Returns false (env->err set) on a bad expression. */
static bool substitute(ScriptEnv *env, const char *in, char *out, size_t cap)
{
    size_t n = 0;
    while (*in && n + 1 < cap) {
        if (in[0] == '$' && in[1] == '{') {
            const char *close = strchr(in + 2, '}');
            if (!close) { env->err = "missing '}'"; return false; }
            char expr[256], num[32];
            size_t len = (size_t)(close - (in + 2));
            if (len >= sizeof expr) len = sizeof expr - 1;
            memcpy(expr, in + 2, len);
            expr[len] = '\0';
            double v = eval(env, expr);
            if (env->err) return false;
            fmt_num(num, sizeof num, v);
            for (const char *c = num; *c && n + 1 < cap; c++) out[n++] = *c;
            in = close + 1;
            continue;
        }
        out[n++] = *in++;
    }
    out[n] = '\0';
    return true;
}

static int g_script_depth = 0;

void edit_cmd_exec_script(Region *r, const char *script, EditScriptReport *rep)
{
    memset(rep, 0, sizeof *rep);
    if (g_script_depth > 4) { snprintf(rep->first_error, sizeof rep->first_error, "scripts nested too deeply"); rep->failed++; return; }
    g_script_depth++;
    /* split into lines */
    size_t len = strlen(script);
    char *buf = malloc(len + 1);
    if (!buf) { g_script_depth--; return; }
    memcpy(buf, script, len + 1);
    char **lines = malloc(sizeof(char *) * SCRIPT_MAX_LINES);
    int nl = 0;
    for (char *p = buf; p && nl < SCRIPT_MAX_LINES;) {
        lines[nl++] = p;
        char *e = strchr(p, '\n');
        if (!e) break;
        *e = '\0';
        p = e + 1;
    }
    ScriptEnv *env = calloc(1, sizeof *env);
    uint32_t h = 2166136261u;
    for (const char *c = script; *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
    env->rng = h | 1u;
    struct { int var; double to, step; int start; } loops[16];
    int nloops = 0;
    char line[2048], err[256];
#define FAIL(msg) do { rep->failed++; if (!rep->first_error[0]) snprintf(rep->first_error, sizeof rep->first_error, "line %d: %.200s", pc + 1, msg); } while (0)
    for (int pc = 0; pc < nl; pc++) {
        char raw[2048];
        str_copy(raw, sizeof raw, lines[pc]);
        char *s = str_trim(raw);
        if (!*s || s[0] == '#' || is_md_fence(s)) continue;
        if (strncmp(s, "end", 3) == 0 && (s[3] == '\0' || s[3] == ' ')) {
            if (!nloops) { FAIL("'end' without 'for'"); continue; }
            double *v = &env->val[loops[nloops - 1].var];
            *v += loops[nloops - 1].step;
            bool again = loops[nloops - 1].step > 0 ? *v <= loops[nloops - 1].to : *v >= loops[nloops - 1].to;
            if (again) pc = loops[nloops - 1].start;
            else nloops--;
            continue;
        }
        if (!substitute(env, s, line, sizeof line)) { FAIL(env->err); continue; }
        if (strncmp(line, "for ", 4) == 0) {
            char name[24], a1[256], a2[256], a3[256] = "1";
            int k = sscanf(line + 4, "%23s %255s %255s %255s", name, a1, a2, a3);
            if (k < 3) { FAIL("usage: for <var> <from> <to> [step]"); continue; }
            double from = eval(env, a1), to = eval(env, a2), step = eval(env, a3);
            if (env->err || step == 0 || nloops >= 16) { FAIL(env->err ? env->err : "bad loop"); continue; }
            double *v = var_ref(env, name, true);
            if (!v) { FAIL("too many variables"); continue; }
            *v = from;
            bool run = step > 0 ? from <= to : from >= to;
            if (!run) { /* skip to the matching end */
                int depth = 1;
                while (depth && ++pc < nl) {
                    char t[64];
                    str_copy(t, sizeof t, lines[pc]);
                    char *ts = str_trim(t);
                    if (strncmp(ts, "for ", 4) == 0) depth++;
                    else if (strncmp(ts, "end", 3) == 0 && (ts[3] == '\0' || ts[3] == ' ')) depth--;
                }
                continue;
            }
            loops[nloops].var = (int)(v - env->val);
            loops[nloops].to = to;
            loops[nloops].step = step;
            loops[nloops].start = pc;
            nloops++;
            continue;
        }
        if (strncmp(line, "set ", 4) == 0) {
            char name[24];
            const char *rest = line + 4;
            while (*rest == ' ') rest++;
            int n = 0;
            while (*rest && *rest != ' ' && n < 23) name[n++] = *rest++;
            name[n] = '\0';
            double v = eval(env, rest);
            if (env->err) { FAIL(env->err); continue; }
            double *ref = var_ref(env, name, true);
            if (!ref) { FAIL("too many variables"); continue; }
            *ref = v;
            continue;
        }
        if (edit_cmd_exec(r, line, err, sizeof err)) rep->executed++;
        else FAIL(err);
    }
    if (nloops) { int pc = nl - 1; FAIL("'for' without 'end'"); }
#undef FAIL
    free(env);
    free(lines);
    free(buf);
    g_script_depth--;
}
