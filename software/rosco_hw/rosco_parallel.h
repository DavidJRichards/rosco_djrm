#ifndef ROSCO_PARALLEL_H
#define ROSCO_PARALLEL_H

#include <stdbool.h>
#include <stdint.h>

/* PLD #2 Parallel Port Register Map (rosco_22v10_par Rev 01) */
#define RPAR_IN_A_ADDR   0x00F00051UL  /* 74HCT541 #1 Read  */
#define RPAR_OUT_A_ADDR  0x00F00053UL  /* 74HCT574 #1 Write */
#define RPAR_IN_B_ADDR   0x00F00055UL  /* 74HCT541 #2 Read  */
#define RPAR_OUT_B_ADDR  0x00F00057UL  /* 74HCT574 #2 Write */

/* Initialize output latches to known state (0x00) and cache shadow values */
void    rpar_init(void);

/* Port A (74HCT541 #1 @ $F00051 / 74HCT574 #1 @ $F00053) */
uint8_t rpar_read_a(void);
void    rpar_write_a(uint8_t val);
uint8_t rpar_get_shadow_a(void);
void    rpar_set_bits_a(uint8_t mask);
void    rpar_clear_bits_a(uint8_t mask);
void    rpar_toggle_bits_a(uint8_t mask);

/* Port B (74HCT541 #2 @ $F00055 / 74HCT574 #2 @ $F00057) */
uint8_t rpar_read_b(void);
void    rpar_write_b(uint8_t val);
uint8_t rpar_get_shadow_b(void);
void    rpar_set_bits_b(uint8_t mask);
void    rpar_clear_bits_b(uint8_t mask);
void    rpar_toggle_bits_b(uint8_t mask);

#endif
