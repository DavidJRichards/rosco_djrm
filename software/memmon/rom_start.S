    .section .text.romboot, "ax"
    .global _rom_start

_rom_start:
    bra.w   _rom_entry          /* 0x00E50000: Entry jump */
    .long   0x4D454D30          /* 0x00E50004: "MEM0" presence signature */

_rom_entry:
    /* Copy initialized .data from Flash (_etext) to RAM (_data_start .. _edata) */
    lea     _etext, %a0
    lea     _data_start, %a1
    lea     _edata, %a2
1:  cmpa.l  %a2, %a1
    bcc.s   2f
    move.l  (%a0)+, (%a1)+
    bra.s   1b

2:  /* Zero .bss (_bss_start .. _bss_end) */
    lea     _bss_start, %a0
    lea     _bss_end, %a1
    moveq   #0, %d0
3:  cmpa.l  %a1, %a0
    bcc.s   4f
    move.l  %d0, (%a0)+
    bra.s   3b

4:  /* Flush 68030 I/D caches (traps harmlessly on 68000) */
    move.l  0x00000010, %a0
    lea     5f(%pc), %a1
    move.l  %a1, 0x00000010
    move.l  %sp, %a1
    .word   0x4E7A, 0x0002      /* movec %cacr, %d0 */
    ori.l   #0x0808, %d0        /* CI + CD */
    .word   0x4E7B, 0x0002      /* movec %d0, %cacr */
5:  movea.l %a1, %sp
    move.l  %a0, 0x00000010

    jsr     kmain
    movea.l 0x00000490, %a0     /* EFP_PROG_EXIT fallback */
    jmp     (%a0)
