#include "rosco_parallel.h"

#define RPAR_IN_A_PTR   ((volatile uint8_t *)RPAR_IN_A_ADDR)
#define RPAR_OUT_A_PTR  ((volatile uint8_t *)RPAR_OUT_A_ADDR)
#define RPAR_IN_B_PTR   ((volatile uint8_t *)RPAR_IN_B_ADDR)
#define RPAR_OUT_B_PTR  ((volatile uint8_t *)RPAR_OUT_B_ADDR)

static uint8_t shadow_a = 0x00;
static uint8_t shadow_b = 0x00;

void rpar_init(void) {
    shadow_a = 0x00;
    shadow_b = 0x00;
    *RPAR_OUT_A_PTR = shadow_a;
    *RPAR_OUT_B_PTR = shadow_b;
}

uint8_t rpar_read_a(void) {
    return *RPAR_IN_A_PTR;
}

void rpar_write_a(uint8_t val) {
    shadow_a = val;
    *RPAR_OUT_A_PTR = shadow_a;
}

uint8_t rpar_get_shadow_a(void) {
    return shadow_a;
}

void rpar_set_bits_a(uint8_t mask) {
    rpar_write_a((uint8_t)(shadow_a | mask));
}

void rpar_clear_bits_a(uint8_t mask) {
    rpar_write_a((uint8_t)(shadow_a & (uint8_t)~mask));
}

void rpar_toggle_bits_a(uint8_t mask) {
    rpar_write_a((uint8_t)(shadow_a ^ mask));
}

uint8_t rpar_read_b(void) {
    return *RPAR_IN_B_PTR;
}

void rpar_write_b(uint8_t val) {
    shadow_b = val;
    *RPAR_OUT_B_PTR = shadow_b;
}

uint8_t rpar_get_shadow_b(void) {
    return shadow_b;
}

void rpar_set_bits_b(uint8_t mask) {
    rpar_write_b((uint8_t)(shadow_b | mask));
}

void rpar_clear_bits_b(uint8_t mask) {
    rpar_write_b((uint8_t)(shadow_b & (uint8_t)~mask));
}

void rpar_toggle_bits_b(uint8_t mask) {
    rpar_write_b((uint8_t)(shadow_b ^ mask));
}
