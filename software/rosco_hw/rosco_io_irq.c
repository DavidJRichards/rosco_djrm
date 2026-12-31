#include "rosco_io_irq.h"

#define BTN_PORT_PTR ((volatile uint8_t *)0x00F0004D)
#define BTN_MASK 0x02

volatile uint32_t rio_irq2_hits = 0;
static uint32_t saved_vec26 = 0;
static uint32_t saved_vec24 = 0;
static bool irq2_installed = false;

extern void rio_irq2_isr(void);

__asm__(".text\n\t"
        ".align 2\n\t"
        "rio_irq2_isr:\n\t"
        "addq.l #1, rio_irq2_hits\n\t"
        "ori.w  #0x0200, (%sp)\n\t"
        "rte\n\t");

static uint32_t get_vbr(void) {
    uint32_t vbr = 0;
    __asm__ volatile("movec %%vbr, %0" : "=r"(vbr));
    return vbr;
}

static void set_sr_ipl(uint16_t mask) {
    uint16_t sr = 0;
    __asm__ volatile("move.w %%sr, %0" : "=d"(sr));
    sr = (uint16_t)((sr & 0xF8FF) | (mask & 0x0700));
    __asm__ volatile("move.w %0, %%sr" : : "d"(sr) : "cc");
}

bool rio_button_pressed(void) {
    return (*BTN_PORT_PTR & BTN_MASK) == 0;
}

void rio_irq2_enable(void) {
    if (irq2_installed) return;
    volatile uint32_t *v26 = (volatile uint32_t *)(get_vbr() + (26UL * 4UL));
    volatile uint32_t *v24 = (volatile uint32_t *)(get_vbr() + (24UL * 4UL));

    set_sr_ipl(0x0700);
    saved_vec26 = *v26;
    saved_vec24 = *v24;
    rio_irq2_hits = 0;
    *v26 = (uint32_t)rio_irq2_isr;
    *v24 = (uint32_t)rio_irq2_isr;
    irq2_installed = true;
    set_sr_ipl(0x0100); /* Enable IRQ2 (Level 2) */
}

void rio_irq2_disable(void) {
    if (!irq2_installed) return;
    volatile uint32_t *v26 = (volatile uint32_t *)(get_vbr() + (26UL * 4UL));
    volatile uint32_t *v24 = (volatile uint32_t *)(get_vbr() + (24UL * 4UL));

    set_sr_ipl(0x0700);
    *v26 = saved_vec26;
    *v24 = saved_vec24;
    irq2_installed = false;
    set_sr_ipl(0x0400); /* Restore standard rosco_m68k IPL mask */
}

void rio_irq2_rearm(void) {
    if (irq2_installed) {
        set_sr_ipl(0x0100);
    }
}

uint32_t rio_irq2_count(void) {
    return rio_irq2_hits;
}
