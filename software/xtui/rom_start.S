#include "mem_map.h"

    .section .text.romboot, "ax"
    .global _rom_start
    .global xtui_rom_api_table

_rom_start:
    bra.w   _rom_entry          /* 0x00E70000: Entry jump */
    .long   0x58545549          /* 0x00E70004: "XTUI" presence signature */

/* ----------------------------------------------------------------------------
 * Fixed XTUI ROM Service Dispatch Table at 0x00E70008 (xtui_rom_api_t)
 * ---------------------------------------------------------------------------- */
xtui_rom_api_table:
    .long   0x58415049                  /* +0x00: api_magic   ("XAPI") */
    .long   0x00010000                  /* +0x04: api_version (v1.0)   */
    .long   xtui_init                   /* +0x08: tui_init             */
    .long   xtui_shutdown               /* +0x0C: tui_shutdown         */
    .long   xtui_clear                  /* +0x10: tui_clear            */
    .long   xtui_refresh                /* +0x14: tui_refresh          */
    .long   xtui_cols                   /* +0x18: tui_cols             */
    .long   xtui_rows                   /* +0x1C: tui_rows             */
    .long   xtui_draw_box               /* +0x20: tui_draw_box         */
    .long   xtui_message_box            /* +0x24: tui_message_box      */
    .long   xtui_confirm_box            /* +0x28: tui_confirm_box      */
    .long   xtui_input_box              /* +0x2C: tui_input_box        */
    .long   xedit_text_file             /* +0x30: edit_text_file       */
    .long   forth_screen_editor_file    /* +0x34: edit_forth_screen    */
    .long   forth_rw_block_file         /* +0x38: rw_forth_block       */
    .long   xra_view_file               /* +0x3C: view_xra_file        */
    .long   xtui_kermit_get             /* +0x40: kermit_get           */
    .long   xtui_kermit_send            /* +0x44: kermit_send          */
    .long   xtui_rom_mon_shell          /* +0x48: mon_shell            */

_rom_entry:
    lea     ROSCO_XTUI_ROM_STACK_TOP, %sp   /* Dedicated XTUI ROM stack, safe from SDB_MEMSIZE */
    lea     _etext, %a0
    lea     _data_start, %a1
    lea     _edata, %a2
1:  cmpa.l  %a2, %a1
    bcc.s   2f
    move.l  (%a0)+, (%a1)+
    bra.s   1b

2:  lea     _bss_start, %a0
    lea     _bss_end, %a1
    moveq   #0, %d0
3:  cmpa.l  %a1, %a0
    bcc.s   4f
    move.l  %d0, (%a0)+
    bra.s   3b

4:  movec   %cacr, %d0
    ori.l   #0x0808, %d0                    /* Flush 68030 I/D caches */
    movec   %d0, %cacr

    jsr     kmain
    movea.l ROSCO_EFP_PROG_EXIT, %a0        /* EFP_PROG_EXIT fallback */
    jmp     (%a0)