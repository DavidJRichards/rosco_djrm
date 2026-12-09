#ifndef DEBUG_H
#define DEBUG_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t d[8];
    uint32_t a[8];   /* a[7] = active SSP at exception */
    uint32_t usp;
    uint32_t pc;
    uint32_t cacr;
    uint32_t vbr;
    uint16_t sr;
    uint16_t valid;
} m68k_regs_t;

const char *lookup_rosco_addr(uint32_t addr);
void debug_init(void);
void cmd_regs(char *args);
void cmd_bp(char *args);
void cmd_bpclear(char *args);
void cmd_syms(char *args);
bool lookup_rosco_symbol(const char *name, uint32_t *val_out);

#endif
