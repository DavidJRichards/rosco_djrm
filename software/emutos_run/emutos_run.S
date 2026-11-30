    .text
    .align 2
    .globl _start

_start:
    /* Mask interrupts cleanly before handing over to EmuTOS */
    move.w  #0x2700, %sr

    /* Flush and disable 68030 Instruction & Data caches (CACR = 0x0808)
     * so EmuTOS starts with a completely clean cache state */
    move.l  #0x00000808, %d0
    movec   %d0, %cacr

    /* Jump directly to EmuTOS entry point at 0x00E10000 */
    jmp     0x00E10000.l
