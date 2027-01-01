#include "serial_con.h"
#include <stdint.h>
#include <machine.h>

#define VEC_TRAP14 (*(volatile uint32_t *)0x000000B8UL)
#define VEC_TRAP15 (*(volatile uint32_t *)0x000000BCUL)
#define VDB_XOSERA_BASE_ADDR (*(volatile uint32_t *)0x0000117CUL)
#define TSR_MAGIC_LONG 0x494B4244UL /* 'IKBD' */

extern void efp_ser_printchar(void);
extern void efp_ser_print(void);
extern void efp_ser_println(void);
extern void trap14_ser_hook(void);
extern void trap15_ser_hook(void);
extern uint32_t saved_trap14_vec;
extern uint32_t saved_trap15_vec;

__asm__(".text\n\t"
        ".align 2\n\t"

        /* Helper: send byte in %d0 to DUART Channel A */
        "ser_tx_d0:\n\t"
        "1: btst    #2, 0x00F00003\n\t"
        "   beq.s   1b\n\t"
        "   move.b  %d0, 0x00F00007\n\t"
        "   rts\n\t"

        /* EFP_PRINTCHAR: char in %d0 */
        "efp_ser_printchar:\n\t"
        "   bra.s   ser_tx_d0\n\t"

        /* EFP_PRINT: null-terminated string in %a0 */
        "efp_ser_print:\n\t"
        "   movem.l %d0/%a0, -(%sp)\n\t"
        "1: move.b  (%a0)+, %d0\n\t"
        "   beq.s   2f\n\t"
        "   bsr.s   ser_tx_d0\n\t"
        "   bra.s   1b\n\t"
        "2: movem.l (%sp)+, %d0/%a0\n\t"
        "   rts\n\t"

        /* EFP_PRINTLN: null-terminated string in %a0 + CRLF */
        "efp_ser_println:\n\t"
        "   bsr.s   efp_ser_print\n\t"
        "   move.l  %d0, -(%sp)\n\t"
        "   moveq   #13, %d0\n\t"
        "   bsr.s   ser_tx_d0\n\t"
        "   moveq   #10, %d0\n\t"
        "   bsr.s   ser_tx_d0\n\t"
        "   move.l  (%sp)+, %d0\n\t"
        "   rts\n\t"

        /* TRAP #14 rosco_m68k BIOS hook: intercept print tasks 0, 1, 4 */
        "trap14_ser_hook:\n\t"
        "   cmp.l   #0, %d1\n\t"
        "   beq.s   .t14_print\n\t"
        "   cmp.l   #1, %d1\n\t"
        "   beq.s   .t14_println\n\t"
        "   cmp.l   #4, %d1\n\t"
        "   beq.s   .t14_printchar\n\t"
        "   move.l  saved_trap14_vec, -(%sp)\n\t"
        "   rts\n\t"

        ".t14_print:\n\t"
        "   bsr.w   efp_ser_print\n\t"
        "   rte\n\t"

        ".t14_println:\n\t"
        "   bsr.w   efp_ser_println\n\t"
        "   rte\n\t"

        ".t14_printchar:\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   rte\n\t"

        /* TRAP #15 Easy68k hook: intercept tasks 0, 1, 6, 13, 14 for serial output */
        "trap15_ser_hook:\n\t"
        "   cmp.b   #14, %d0\n\t"
        "   beq.s   .t15_print_z\n\t"
        "   cmp.b   #13, %d0\n\t"
        "   beq.s   .t15_println_z\n\t"
        "   cmp.b   #6, %d0\n\t"
        "   beq.s   .t15_putchar\n\t"
        "   cmp.b   #1, %d0\n\t"
        "   beq.s   .t15_print_len\n\t"
        "   cmp.b   #0, %d0\n\t"
        "   beq.s   .t15_println_len\n\t"
        "   move.l  saved_trap15_vec, -(%sp)\n\t"
        "   rts\n\t"

        ".t15_putchar:\n\t"
        "   move.l  %d0, -(%sp)\n\t"
        "   move.b  %d1, %d0\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   move.l  (%sp)+, %d0\n\t"
        "   rte\n\t"

        ".t15_print_z:\n\t"
        "   movem.l %d0/%a0, -(%sp)\n\t"
        "   movea.l %a1, %a0\n\t"
        "   bsr.w   efp_ser_print\n\t"
        "   movem.l (%sp)+, %d0/%a0\n\t"
        "   rte\n\t"

        ".t15_println_z:\n\t"
        "   movem.l %d0/%a0, -(%sp)\n\t"
        "   movea.l %a1, %a0\n\t"
        "   bsr.w   efp_ser_println\n\t"
        "   movem.l (%sp)+, %d0/%a0\n\t"
        "   rte\n\t"

        ".t15_print_len:\n\t"
        "   movem.l %d0-%d1/%a1, -(%sp)\n\t"
        "   and.w   #0xFFFF, %d1\n\t"
        "   beq.s   2f\n\t"
        "   subq.w  #1, %d1\n\t"
        "1: move.b  (%a1)+, %d0\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   dbf     %d1, 1b\n\t"
        "2: movem.l (%sp)+, %d0-%d1/%a1\n\t"
        "   rte\n\t"

        ".t15_println_len:\n\t"
        "   movem.l %d0-%d1/%a1, -(%sp)\n\t"
        "   and.w   #0xFFFF, %d1\n\t"
        "   beq.s   2f\n\t"
        "   subq.w  #1, %d1\n\t"
        "1: move.b  (%a1)+, %d0\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   dbf     %d1, 1b\n\t"
        "2: moveq   #13, %d0\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   moveq   #10, %d0\n\t"
        "   bsr.w   ser_tx_d0\n\t"
        "   movem.l (%sp)+, %d0-%d1/%a1\n\t"
        "   rte\n\t"

        ".data\n\t"
        ".align 4\n\t"
        "saved_trap14_vec:\n\t"
        "   .long 0\n\t"
        "saved_trap15_vec:\n\t"
        "   .long 0\n\t"
        ".text\n\t");

static void *saved_print;
static void *saved_println;
static void *saved_printchar;
static bool con_active = false;

void serial_con_enable(void) {
    if (con_active) return;

    saved_print = (void *)_EFP_PRINT;
    saved_println = (void *)_EFP_PRINTLN;
    saved_printchar = (void *)_EFP_PRINTCHAR;
    saved_trap14_vec = VEC_TRAP14;
    saved_trap15_vec = VEC_TRAP15;

    _EFP_PRINT = (void *)efp_ser_print;
    _EFP_PRINTLN = (void *)efp_ser_println;
    _EFP_PRINTCHAR = (void *)efp_ser_printchar;
    VEC_TRAP14 = (uint32_t)(uintptr_t)trap14_ser_hook;
    VEC_TRAP15 = (uint32_t)(uintptr_t)trap15_ser_hook;
    con_active = true;
}

static bool restore_from_tsr_state(void) {
    uint32_t entry = (uint32_t)(uintptr_t)_EFP_INPUTCHAR;
    if (entry < 0x00010000UL || entry >= 0x00E00000UL) {
        return false;
    }
    for (uint32_t addr = entry; addr < entry + 0x400UL; addr += 2) {
        if (*(volatile uint32_t *)addr == TSR_MAGIC_LONG) {
            uint32_t old_print = *(volatile uint32_t *)(addr + 64);
            uint32_t old_println = *(volatile uint32_t *)(addr + 68);
            uint32_t old_pchar = *(volatile uint32_t *)(addr + 72);
            uint32_t old_t15 = *(volatile uint32_t *)(addr + 76);

            if (old_print == 0 || old_println == 0 || old_pchar == 0 || old_t15 == 0) {
                return false;
            }

            _EFP_PRINT = (void (*)(void))(uintptr_t)old_print;
            _EFP_PRINTLN = (void (*)(void))(uintptr_t)old_println;
            _EFP_PRINTCHAR = (void (*)(void))(uintptr_t)old_pchar;
            VEC_TRAP15 = old_t15;
            return true;
        }
    }
    return false;
}

bool serial_con_restore(void) {
    if (VDB_XOSERA_BASE_ADDR == 0) {
        return false;
    }

    if (con_active) {
        _EFP_PRINT = saved_print;
        _EFP_PRINTLN = saved_println;
        _EFP_PRINTCHAR = saved_printchar;
        VEC_TRAP14 = saved_trap14_vec;
        VEC_TRAP15 = saved_trap15_vec;
        con_active = false;
        return true;
    }

    return restore_from_tsr_state();
}

bool serial_con_is_active(void) {
    return con_active || ((uint32_t)(uintptr_t)_EFP_PRINT < 0x00E00000UL);
}
