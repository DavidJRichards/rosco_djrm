    .section .text.romboot, "ax"
    .global _rom_start

_rom_start:
    bra.w   _rom_entry          /* 0x00E70000: Entry jump */
    .long   0x58545549          /* 0x00E70004: "XTUI" presence signature */

_rom_entry:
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
    ori.l   #0x0808, %d0        /* Flush 68030 I/D caches */
    movec   %d0, %cacr

    jsr     kmain
    movea.l 0x00000490, %a0     /* EFP_PROG_EXIT fallback */
    jmp     (%a0)
