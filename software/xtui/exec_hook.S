| 68030 EFP_PROG_EXIT child launcher & return hook for xtui
        .text
        .align  2
        .global launch_and_return

launch_and_return:
        move.l  4(%sp), %a0             | entry address (0x00040000)
        movem.l %d2-%d7/%a2-%a6, -(%sp) | save xtui callee-saved registers
        move.l  0x00000490.w, saved_exit
        move.l  %sp, saved_sp
        move.l  #child_exit_return, 0x00000490.w
        move.l  #0x0808, %d0
        movec   %d0, %cacr              | flush 68030 I/D caches
        jmp     (%a0)

child_exit_return:
        move.l  saved_exit, 0x00000490.w
        movea.l saved_sp, %sp
        move.l  #0x0808, %d0
        movec   %d0, %cacr
        movem.l (%sp)+, %d2-%d7/%a2-%a6 | restore xtui callee-saved registers
        rts                             | return straight back to run_sd_binary()

        .bss
        .align  4
saved_exit:
        .long   0
saved_sp:
        .long   0
