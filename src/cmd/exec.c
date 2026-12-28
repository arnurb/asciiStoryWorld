/* exec.c — runs one command line: looks the command up in the tables. */
#include "cmd_internal.h"

static const CmdDef *const TABLES[] = { CMD_EDIT, CMD_GEN };

static const CmdDef *lookup(const char *name)
{
    for (size_t t = 0; t < sizeof TABLES / sizeof TABLES[0]; t++)
        for (const CmdDef *c = TABLES[t]; c->name; c++)
            if (strcmp(c->name, name) == 0) return c;
    return NULL;
}

void edit_cmd_write_help(FILE *f)
{
    for (size_t t = 0; t < sizeof TABLES / sizeof TABLES[0]; t++)
        for (const CmdDef *c = TABLES[t]; c->name; c++)
            fprintf(f, "%s\n", c->usage[0] ? c->usage : c->name);
}

bool edit_cmd_exec(Region *r, const char *line, char *err, size_t errcap)
{
    Args a;
    split_args(line, &a);
    if (a.argc == 0 || a.argv[0][0] == '#') return true;
    if (strcmp(a.argv[0], "help") == 0) { /* usage of one command, or the list of names */
        const CmdDef *c = a.argc > 1 ? lookup(a.argv[1]) : NULL;
        if (c) return set_err(err, errcap, "%s", c->usage[0] ? c->usage : c->name), true;
        size_t n = 0;
        n += (size_t)snprintf(err, errcap, "commands:");
        for (size_t t = 0; t < sizeof TABLES / sizeof TABLES[0]; t++)
            for (const CmdDef *d = TABLES[t]; d->name && n < errcap; d++) n += (size_t)snprintf(err + n, errcap - n, " %s", d->name);
        return true;
    }
    const CmdDef *c = lookup(a.argv[0]);
    if (!c) return set_err(err, errcap, "unknown command '%s' (try: help)", a.argv[0]);
    return c->run(r, &a, line, err, errcap);
}
