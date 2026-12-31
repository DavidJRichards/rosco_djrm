#include <stdint.h>
#include "rosco_parallel.h"

#define SYS_TICK_100HZ (*(volatile uint32_t *)0x0000040CUL)

void kmain(void) {
    rpar_init();
    while (1) {
        for (uint8_t bit = 0; bit < 8; bit++) {
            rpar_write_a((uint8_t)(1U << bit));
            uint32_t t0 = SYS_TICK_100HZ;
            while ((uint32_t)(SYS_TICK_100HZ - t0) < 15UL) { /* 150 ms exact */
            }
        }
    }
}
