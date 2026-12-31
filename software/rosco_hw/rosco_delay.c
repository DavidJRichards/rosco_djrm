#include "rosco_delay.h"

uint32_t rdelay_scale_x16 = 40; /* Calibrated (loops/us * 16); default 20 MHz */

void rdelay_calibrate(void) {
    uint16_t saved_sr = 0;
    __asm__ volatile("move.w %%sr, %0" : "=d"(saved_sr));
    uint16_t run_sr = (uint16_t)((saved_sr & 0xF8FF) | 0x0200); /* Ensure IRQ3 (100Hz) active */
    __asm__ volatile("move.w %0, %%sr" : : "d"(run_sr) : "cc");

#if defined(__mc68030__)
    uint32_t saved_cacr = 0;
    uint32_t zero_cacr = 0;
    __asm__ volatile("movec %%cacr, %0\n\t"
                     "movec %1, %%cacr"
                     : "=d"(saved_cacr)
                     : "d"(zero_cacr));
#endif

    /* _TIMER_100HZ is at 0x0000040C per rosco_m68k stage1/cpuspeed.c */
    volatile uint32_t *sys_tick = (volatile uint32_t *)0x0000040C;
    uint32_t start_tick = *sys_tick;
    uint32_t guard = 0;
    while (*sys_tick == start_tick && guard < 500000UL) {
        guard++;
    }

    if (*sys_tick != start_tick) {
        /* Measure exact dbra loops across 10 hardware ticks = 100.0 ms (100,000 us) */
        uint32_t t0 = *sys_tick;
        uint32_t blocks = 0;
        while ((uint32_t)(*sys_tick - t0) < 10UL && blocks < 500000UL) {
            uint16_t c = 100;
            __asm__ volatile("1: dbra %0, 1b\n\t" : "+d"(c) : : "cc", "memory");
            blocks++;
        }
        uint32_t total_loops = blocks * 104UL;
        uint32_t calc_x16 = (total_loops * 16UL) / 100000UL;
        if (calc_x16 >= 4 && calc_x16 <= 200) {
            rdelay_scale_x16 = calc_x16;
        }
    }

#if defined(__mc68030__)
    __asm__ volatile("movec %0, %%cacr" : : "d"(saved_cacr));
#endif

    __asm__ volatile("move.w %0, %%sr" : : "d"(saved_sr) : "cc");
}

void rdelay_ms(uint32_t ms) {
#if defined(__mc68030__)
    uint32_t saved_cacr = 0;
    uint32_t zero_cacr = 0;
    __asm__ volatile("movec %%cacr, %0\n\tmovec %1, %%cacr" : "=d"(saved_cacr) : "d"(zero_cacr));
#endif
    for (uint32_t m = 0; m < ms; m++) {
        rdelay_us(1000UL);
    }
#if defined(__mc68030__)
    __asm__ volatile("movec %0, %%cacr" : : "d"(saved_cacr));
#endif
}
