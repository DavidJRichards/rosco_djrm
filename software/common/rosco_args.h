#ifndef ROSCO_ARGS_H
#define ROSCO_ARGS_H

#include <stdbool.h>
#include <stdint.h>

#define ROSCO_ARGS_ADDR  0x00000500UL
#define ROSCO_ARGS_MAGIC 0x41524753UL  /* "ARGS" */
#define ROSCO_MAX_ARGC   16
#define ROSCO_ARGS_POOL  256

typedef struct {
    uint32_t magic;                  /* ROSCO_ARGS_MAGIC when valid */
    int32_t  argc;                   /* 1..ROSCO_MAX_ARGC */
    char    *argv[ROSCO_MAX_ARGC];   /* Pointers into pool[] */
    char     pool[ROSCO_ARGS_POOL];  /* NUL-terminated argument strings */
} rosco_args_t;

/* Called by launcher (mon_cmd, xtui, kemojo_ikbd) before jumping to .BIN */
void rosco_set_args_from_cmdline(const char *prog_name, const char *arg_str);

/* Called by target .BIN inside kmain() to consume argc/argv (clears magic on read) */
bool rosco_get_args(int *out_argc, char ***out_argv);

#endif /* ROSCO_ARGS_H */
