#include "rosco_args.h"
#include <stddef.h>
#include <string.h>

void rosco_set_args_from_cmdline(const char *prog_name, const char *arg_str) {
    volatile rosco_args_t *blk = (volatile rosco_args_t *)ROSCO_ARGS_ADDR;
    blk->magic = 0;
    int argc = 0;
    size_t ppos = 0;
    char *pool = (char *)blk->pool;

    /* argv[0] = program name */
    if (prog_name && prog_name[0] != '\0') {
        size_t len = strlen(prog_name);
        if (len >= ROSCO_ARGS_POOL - 2U) len = ROSCO_ARGS_POOL - 2U;
        memcpy(pool + ppos, prog_name, len);
        pool[ppos + len] = '\0';
        blk->argv[argc++] = pool + ppos;
        ppos += len + 1U;
    }

    /* Tokenize whitespace-separated or "quoted" arguments */
    const char *p = arg_str;
    while (p && *p && argc < ROSCO_MAX_ARGC && ppos + 2U < ROSCO_ARGS_POOL) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0') break;
        char quote = 0;
        if (*p == '"' || *p == '\'') quote = *p++;
        size_t start = ppos;
        while (*p && ppos + 1U < ROSCO_ARGS_POOL) {
            if (quote) {
                if (*p == quote) {
                    p++;
                    break;
                }
            } else if (*p == ' ' || *p == '\t') {
                break;
            }
            pool[ppos++] = *p++;
        }
        pool[ppos++] = '\0';
        blk->argv[argc++] = pool + start;
    }

    blk->argc = argc;
    blk->magic = ROSCO_ARGS_MAGIC;
}

bool rosco_get_args(int *out_argc, char ***out_argv) {
    volatile rosco_args_t *blk = (volatile rosco_args_t *)ROSCO_ARGS_ADDR;
    if (blk->magic != ROSCO_ARGS_MAGIC || blk->argc <= 0 || blk->argc > ROSCO_MAX_ARGC) {
        if (out_argc) *out_argc = 0;
        if (out_argv) *out_argv = (char **)0;
        return false;
    }
    if (out_argc) *out_argc = (int)blk->argc;
    if (out_argv) *out_argv = (char **)blk->argv;
    blk->magic = 0; /* Consume once so next bare launch sees no stale args */
    return true;
}
