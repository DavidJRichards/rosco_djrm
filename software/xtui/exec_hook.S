| Clean 68030 binary launcher for xtui with EFP_PROG_EXIT return hook + stack frame preservation
#include "mem_map.h"

        .text
        .align  2
        .global launch_and_return

launch_and_return:
        move.l  4(%sp), %a0                 | entry address (0x00100000)
        movem.l %d2-%d7/%a2-%a6, -(%sp)     | save callee-saved registers (44 bytes)
        move.l  %sp, saved_sp               | save xtui stack pointer

        | Copy top 256 bytes (64 longs) of xtui stack frame into .bss so SDB_MEMSIZE cannot clobber it
        move.l  %sp, %a1
        lea.l   saved_stack_buf, %a2
        moveq   #63, %d0
.save_stk:
        move.l  (%a1)+, (%a2)+
        dbra    %d0, .save_stk

        move.l  ROSCO_EFP_PROG_EXIT, %d0    | save original EFP_PROG_EXIT
        move.l  %d0, saved_efp_exit
        lea.l   .prog_exit_return(%pc), %a1
        move.l  %a1, ROSCO_EFP_PROG_EXIT    | redirect EFP_PROG_EXIT back to xtui

        movec   %cacr, %d0
        or.l    #0x0808, %d0                | flush 68030 I/D caches
        movec   %d0, %cacr
        jmp     (%a0)                       | transfer control to loaded .BIN (_init)

.prog_exit_return:
        move.l  saved_efp_exit, %d0
        move.l  %d0, ROSCO_EFP_PROG_EXIT    | restore original EFP_PROG_EXIT
        move.l  saved_sp, %sp               | restore xtui stack pointer

        | Restore top 256 bytes (64 longs) of xtui stack frame from .bss
        move.l  %sp, %a1
        lea.l   saved_stack_buf, %a2
        moveq   #63, %d0
.rest_stk:
        move.l  (%a2)+, (%a1)+
        dbra    %d0, .rest_stk

        movem.l (%sp)+, %d2-%d7/%a2-%a6     | restore callee-saved registers
        rts

        .bss
        .align  2
saved_sp:
        .long   0
saved_efp_exit:
        .long   0
saved_stack_buf:
        .space  256
