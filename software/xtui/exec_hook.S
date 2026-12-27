| Clean 68030 binary launcher for xtui (matches memmon flush_caches + ROM EFP_PROG_EXIT)
        .text
        .align  2
        .global launch_and_return

launch_and_return:
        move.l  4(%sp), %a0             | entry address (0x00080000)
        movec   %cacr, %d0
        or.l    #0x0808, %d0            | flush 68030 I/D caches while preserving enable bits
        movec   %d0, %cacr
        jmp     (%a0)                   | transfer control to loaded .BIN (_init)
