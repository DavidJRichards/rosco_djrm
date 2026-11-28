#ifndef ROSCO_DELAY_H
#define ROSCO_DELAY_H

#include <stdint.h>

extern uint32_t rdelay_scale_x16;

void rdelay_calibrate(void);

static inline void rdelay_us(uint32_t us) {
    uint32_t count = (us * rdelay_scale_x16) >> 4;
    if (count == 0) return;
    while (count > 0) {
        uint16_t chunk = (count > 60000UL) ? 60000U : (uint16_t)count;
        count -= chunk;
        __asm__ volatile ("1: dbra %0, 1b\n\t" : "+d" (chunk) : : "cc", "memory");
    }
}

void rdelay_ms(uint32_t ms);

#endif
