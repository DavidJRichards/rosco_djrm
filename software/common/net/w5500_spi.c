#include "w5500_spi.h"
#include "W5500.h"

/* XR68C681 DUART Output Port Strobes (DUART_BASE_MBR2 = 0x00F00001) */
#define DUART_OPR_SET (*(volatile uint8_t *)0x00F0001DUL)   /* Write 1 -> Pin LOW */
#define DUART_OPR_RESET (*(volatile uint8_t *)0x00F0001FUL) /* Write 1 -> Pin HIGH */

#define SPI_CS0_BIT (1U << 2)  /* OP2: Onboard microSD CS (Keep HIGH) */
#define SPI_SCK_BIT (1U << 4)  /* OP4: SCLK */
#define SPI_COPI_BIT (1U << 6) /* OP6: MOSI */
#define SPI_CS1_BIT (1U << 7)  /* OP7: CS2 for W5500 */

/* Unrolled 68030 DUART SPI routines (ported from rosco_m68k dua_spi_asm.asm) */
extern void spi_send_buffer(const void *data, int count);
extern uint8_t spi_read_byte(void);
extern void spi_read_buffer(void *data, int count);

__asm__("   .text\n"
        "   .align 2\n"
        "spi_send_buffer:\n"
        "   move.l  8(%sp),%d0\n"
        "   ble.w   1f\n"
        "   move.l  4(%sp),%a0\n"
        "   movem.l %d2-%d6/%a2,-(%sp)\n"
        "   move.l  #0x00F0001D,%a1\n" /* W_OPR_SETCMD (Pin LOW) */
        "   lea.l   2(%a1),%a2\n"      /* W_OPR_RESETCMD (Pin HIGH) */
        "   moveq.l #0x10,%d2\n"       /* SPI_SCK  (1 << 4) */
        "   moveq.l #0x40,%d3\n"       /* SPI_COPI (1 << 6) */
        "   moveq.l #0x50,%d4\n"       /* SPI_SCK | SPI_COPI */
        "2:\n"
        "   move.b  (%a0)+,%d1\n"
        "   .rept   8\n"
        "   add.b   %d1,%d1\n"
        "   scs     %d6\n"
        "   and.b   %d3,%d6\n"
        "   move.b  %d6,%d5\n"
        "   eor.b   %d4,%d5\n"
        "   move.b  %d5,(%a1)\n"
        "   move.b  %d6,(%a2)\n"
        "   move.b  %d2,(%a2)\n"
        "   .endr\n"
        "   subq.l  #1,%d0\n"
        "   bne.w   2b\n"
        "   movem.l (%sp)+,%d2-%d6/%a2\n"
        "1:\n"
        "   rts\n"
        "\n"
        "   .align 2\n"
        "spi_read_byte:\n"
        "   movem.l %d2-%d3/%a2,-(%sp)\n"
        "   move.l  #0x00F0001B,%a0\n" /* R_INPUTPORT */
        "   lea.l   2(%a0),%a1\n"      /* W_OPR_SETCMD (Pin LOW) */
        "   lea.l   2(%a1),%a2\n"      /* W_OPR_RESETCMD (Pin HIGH) */
        "   moveq.l #0x10,%d1\n"       /* SPI_SCK (1 << 4) */
        "   moveq.l #2,%d2\n"          /* SPI_CIPO bit 2 (IP2) */
        "   moveq.l #0,%d0\n"
        "   .rept   8\n"
        "   add.b   %d0,%d0\n"
        "   move.b  %d1,(%a1)\n"
        "   btst.b  %d2,(%a0)\n"
        "   sne     %d3\n"
        "   sub.b   %d3,%d0\n"
        "   move.b  %d1,(%a2)\n"
        "   .endr\n"
        "   movem.l (%sp)+,%d2-%d3/%a2\n"
        "   rts\n"
        "\n"
        "   .align 2\n"
        "spi_read_buffer:\n"
        "   move.l  8(%sp),%d0\n"
        "   ble.w   1f\n"
        "   move.l  4(%sp),%a0\n"
        "   movem.l %d2-%d4/%a2-%a3,-(%sp)\n"
        "   move.l  #0x00F0001B,%a1\n" /* R_INPUTPORT */
        "   lea.l   2(%a1),%a2\n"      /* W_OPR_SETCMD (Pin LOW) */
        "   lea.l   2(%a2),%a3\n"      /* W_OPR_RESETCMD (Pin HIGH) */
        "   moveq.l #0x10,%d1\n"       /* SPI_SCK (1 << 4) */
        "   moveq.l #2,%d2\n"          /* SPI_CIPO bit 2 (IP2) */
        "2:\n"
        "   .rept   8\n"
        "   add.b   %d4,%d4\n"
        "   move.b  %d1,(%a2)\n"
        "   btst.b  %d2,(%a1)\n"
        "   sne     %d3\n"
        "   sub.b   %d3,%d4\n"
        "   move.b  %d1,(%a3)\n"
        "   .endr\n"
        "   move.b  %d4,(%a0)+\n"
        "   subq.l  #1,%d0\n"
        "   bne.w   2b\n"
        "   movem.l (%sp)+,%d2-%d4/%a2-%a3\n"
        "1:\n"
        "   rts\n");

static inline void cs_select(void) {
    DUART_OPR_RESET = SPI_CS0_BIT; /* Keep microSD deselected (HIGH) */
    DUART_OPR_SET = SPI_SCK_BIT;   /* SCLK idle LOW (SPI Mode 0) */
    DUART_OPR_SET = SPI_CS1_BIT;   /* W5500 CS2 (OP7) LOW */
}

static inline void cs_deselect(void) {
    DUART_OPR_RESET = SPI_CS1_BIT; /* W5500 CS2 (OP7) HIGH */
}

void w5500_spi_init(void) {
    DUART_OPR_RESET = SPI_CS0_BIT | SPI_CS1_BIT; /* Both CS lines HIGH */
    DUART_OPR_SET = SPI_SCK_BIT | SPI_COPI_BIT;
}

uint8_t w5500_read_byte(uint16_t reg, uint8_t block) {
    uint8_t hdr[3] = {(uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU), (uint8_t)(block | RWB_READ | FDM1)};
    cs_select();
    spi_send_buffer(hdr, 3);
    uint8_t val = spi_read_byte();
    cs_deselect();
    return val;
}

void w5500_write_byte(uint16_t reg, uint8_t block, uint8_t data) {
    uint8_t pkt[4] = {(uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU), (uint8_t)(block | RWB_WRITE | FDM1), data};
    cs_select();
    spi_send_buffer(pkt, 4);
    cs_deselect();
}

uint16_t w5500_read_word(uint16_t reg, uint8_t block) {
    uint8_t buf[2];
    w5500_read_bytes(reg, block, buf, 2);
    return (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
}

void w5500_write_word(uint16_t reg, uint8_t block, uint16_t data) {
    uint8_t buf[2] = {(uint8_t)(data >> 8), (uint8_t)(data & 0xFFU)};
    w5500_write_bytes(reg, block, buf, 2);
}

void w5500_read_bytes(uint16_t reg, uint8_t block, uint8_t *buf, uint16_t len) {
    if (len == 0U) return;
    uint8_t hdr[3] = {(uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU), (uint8_t)(block | RWB_READ | VDM)};
    cs_select();
    spi_send_buffer(hdr, 3);
    spi_read_buffer(buf, (int)len);
    cs_deselect();
}

void w5500_write_bytes(uint16_t reg, uint8_t block, const uint8_t *buf, uint16_t len) {
    if (len == 0U) return;
    uint8_t hdr[3] = {(uint8_t)(reg >> 8), (uint8_t)(reg & 0xFFU), (uint8_t)(block | RWB_WRITE | VDM)};
    cs_select();
    spi_send_buffer(hdr, 3);
    spi_send_buffer(buf, (int)len);
    cs_deselect();
}
