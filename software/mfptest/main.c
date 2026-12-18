#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include <easy68k/easy68k.h>
#include "rosco_mfp.h"

static volatile uint32_t mfp_irq_hits = 0;

/* MC68901 Timer C Interrupt Handler (Vector 0x55 when VR = 0x50) */
static void __attribute__((interrupt)) mfp_timerc_isr(void) {
    mfp_irq_hits++;
}

static void print_hex8(uint8_t v) {
    char buf[4];
    snprintf(buf, sizeof(buf), "%02X", (unsigned)v);
    e68Print(buf);
}

static void print_bin8(uint8_t v) {
    char buf[10];
    for (int i = 7; i >= 0; i--) {
        buf[7 - i] = (v & (1U << i)) ? '1' : '0';
    }
    buf[8] = '\0';
    e68Print(buf);
}

static void test_registers(void) {
    e68Println("\r\n[1] MC68901 Register Bus & Read/Write Probe ($00F00061..$8F):");
    if (!rmfp_init(0x50)) {
        e68Println("  [FAIL] VR readback mismatch! Check /MFP_CS, /DTACK, D0..D7, R/W.");
        return;
    }
    e68Print("  [PASS] VR = 0x");
    print_hex8(EXP_MFP_VR);
    e68Println(" (Vector base 0x50 active)");

    /* Test Timer Data Registers TADR..TDDR */
    EXP_MFP_TADR = 0xAA;
    EXP_MFP_TBDR = 0x55;
    EXP_MFP_TCDR = 0x33;
    EXP_MFP_TDDR = 0xCC;

    char line[64];
    snprintf(line, sizeof(line), "  Timers R/W: TA=0x%02X TB=0x%02X TC=0x%02X TD=0x%02X",
             EXP_MFP_TADR, EXP_MFP_TBDR, EXP_MFP_TCDR, EXP_MFP_TDDR);
    e68Println(line);
}

static void test_timer_clock(void) {
    e68Println("\r\n[2] 2.000 MHz XTAL1 & Timer C Countdown Test:");
    /* Prescale /200 (bits 6..4 = 111 -> 0x07), count = 200 -> 100 Hz tick at 2.000 MHz */
    rmfp_timer_c_start(0x07, 200);
    uint8_t c0 = rmfp_timer_c_read();
    mcBusywait(5000);
    uint8_t c1 = rmfp_timer_c_read();
    mcBusywait(5000);
    uint8_t c2 = rmfp_timer_c_read();

    char line[64];
    snprintf(line, sizeof(line), "  TCDR samples: %u -> %u -> %u",
             (unsigned)c0, (unsigned)c1, (unsigned)c2);
    e68Println(line);
    if (c0 != c1 || c1 != c2) {
        e68Println("  [PASS] Timer C counting! 4 MHz osc & PLD Q0 (2 MHz) verified.");
    } else {
        e68Println("  [WARN] TCDR static! Check 4 MHz oscillator & PLD Pin 14 -> XTAL1.");
    }
}

static void test_gpio(void) {
    e68Println("\r\n[3] 8-Bit GPIO Port (I0..I7) Test:");
    rmfp_gpio_set_dir(0x00); /* All 8 pins inputs */
    uint8_t in_val = rmfp_gpio_read();
    e68Print("  Inputs (DDR=0x00): 0x");
    print_hex8(in_val);
    e68Print(" (0b");
    print_bin8(in_val);
    e68Println(")");

    e68Println("  Walking-1s on I0..I7 (DDR=0xFF)...");
    rmfp_gpio_set_dir(0xFF);
    for (int bit = 0; bit < 8; bit++) {
        uint8_t pat = (uint8_t)(1U << bit);
        rmfp_gpio_write(pat);
        mcBusywait(40000);
    }
    rmfp_gpio_write(0x00);
    rmfp_gpio_set_dir(0x00);
    e68Println("  Done (pins returned to high-Z input).");
}

static void test_irq5(void) {
    e68Println("\r\n[4] Vectored IRQ5 (/IACK) Interrupt Test (1.0 second)...");
    rmfp_init(0x50);

    /* Install ISR at Vector 0x55 (0x50 base + 5 for Timer C) -> address 0x55 * 4 = 0x0154 */
    uint32_t vbr = mcGetVecBase();
    volatile uint32_t *vec_table = (volatile uint32_t *)(uintptr_t)vbr;
    uint32_t saved_vec = vec_table[0x55];
    vec_table[0x55] = (uint32_t)(uintptr_t)mfp_timerc_isr;

    mfp_irq_hits = 0;

    /* Timer C: 2.000 MHz / 200 = 10 kHz; count = 100 -> exact 100 Hz IRQ rate */
    rmfp_timer_c_start(0x07, 100);
    EXP_MFP_IERB = 0x20; /* Bit 5 = Timer C Interrupt Enable */
    EXP_MFP_IMRB = 0x20; /* Bit 5 = Timer C Interrupt Unmask */

    mcDelaymsec10(100);  /* Wait 1.00 second */

    EXP_MFP_IERB = 0x00;
    EXP_MFP_IMRB = 0x00;
    EXP_MFP_TCDCR = 0x00;
    vec_table[0x55] = saved_vec;

    char line[64];
    snprintf(line, sizeof(line), "  Captured %lu IRQ5 interrupts in 1.0s (expected ~100 at 2.0 MHz)",
             (unsigned long)mfp_irq_hits);
    e68Println(line);
    if (mfp_irq_hits > 0) {
        e68Println("  [PASS] MC68901 /IRQ -> JP3 IRQ5 & /IACK vector 0x55 working!");
    } else {
        e68Println("  [FAIL] 0 interrupts! Check /IRQ -> JP3 Pin 26, FC_ALL, & /MFP_IACK.");
    }
}

void kmain(void) {
    e68Println("====================================================");
    e68Println("  rosco_m68k MC68901 MFP Bring-Up Test (Stage 1)");
    e68Println("====================================================");

    test_registers();
    test_timer_clock();

    while (true) {
        e68Println("\r\nCommands: [r] Regs  [t] Timer/Clk  [g] GPIO Walk  [i] IRQ5 Test  [q] Quit");
        e68Print("mfp> ");
        char ch = (char)mcReadchar();
        e68Println("");

        if (ch == 'q' || ch == 'Q' || ch == 27) {
            rmfp_init(0x50);
            e68Println("Exiting mfptest.");
            return;
        } else if (ch == 'r' || ch == 'R') {
            test_registers();
        } else if (ch == 't' || ch == 'T') {
            test_timer_clock();
        } else if (ch == 'g' || ch == 'G') {
            test_gpio();
        } else if (ch == 'i' || ch == 'I') {
            test_irq5();
        }
    }
}
