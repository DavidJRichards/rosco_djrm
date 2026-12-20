#ifndef SDLOAD_H
#define SDLOAD_H

bool load_sd_binary(const char *raw_name, uint32_t load_addr);
void cmd_load(char *args);
void cmd_save(char *args);

#endif
