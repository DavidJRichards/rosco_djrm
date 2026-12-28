#ifndef MON_CMD_H
#define MON_CMD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t current_addr;
    uint32_t last_load_addr;
    uint32_t last_load_len;
    bool     quit_requested;
} mon_state_t;

void mon_init(mon_state_t *st);
void mon_print_help(void);
bool mon_exec_line(mon_state_t *st, char *line);

#endif /* MON_CMD_H */
