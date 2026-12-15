#ifndef KERMIT_H
#define KERMIT_H

#include <stdint.h>
#include <stdbool.h>

uint32_t kermit_receive(uint32_t dest_addr, char *filename_out, uint32_t max_name_len);
void cmd_rx(char *args, bool auto_save_sd);

#endif
