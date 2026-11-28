#ifndef BUS_H
#define BUS_H

#include <stdbool.h>
#include <stdint.h>

uint32_t get_cacr(void);
void set_cacr(uint32_t cacr);
void toggle_data_cache(void);
void flush_caches(void);

bool safe_read8(uint32_t addr, uint8_t *out);
bool safe_read16(uint32_t addr, uint16_t *out);
bool safe_read32(uint32_t addr, uint32_t *out);

bool safe_write8(uint32_t addr, uint8_t val);
bool safe_write16(uint32_t addr, uint16_t val);
bool safe_write32(uint32_t addr, uint32_t val);

bool check_exp_board(void);

#endif
