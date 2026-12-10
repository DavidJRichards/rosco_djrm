#ifndef SYMBOLS_H
#define SYMBOLS_H

#include <stdbool.h>
#include <stdint.h>

const char *lookup_rosco_addr(uint32_t addr);
bool lookup_rosco_symbol(const char *name, uint32_t *addr_out);
void cmd_syms(char *args);

#endif

