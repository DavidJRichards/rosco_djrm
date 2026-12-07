#ifndef DISASM_H
#define DISASM_H

#include <stdint.h>

/* Disassemble a single instruction (or vector/SDB longword) at `addr`,
 * print the formatted line via easy68k, and return the next address. */
uint32_t disasm_one_instruction(uint32_t addr);

/* Disassemble `cnt` consecutive instructions starting at `addr`.
 * If `nextpc` is non-NULL, stores the ending address in `*nextpc`. */
void m68k_disasm(uint32_t addr, uint32_t *nextpc, int cnt);

void cmd_disasm(char *args, uint32_t *last_addr);

#endif /* DISASM_H */
