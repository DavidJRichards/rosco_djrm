| Clean 68030 binary launcher for xtui with EFP_PROG_EXIT return hook
#include "mem_map.h"

        .text
        .align  2
        .global launch_and_return

launch_and_return:
        move.l  (%sp)+, saved_ret_addr      | pop caller return address into .bss
        move.l  (%sp), %a0                  | entry address (0x00100000)
        move.l  %sp, saved_sp               | save caller %sp (pointing at arg0)
        lea.l   private_stack_top, %sp      | switch to private .bss stack (untouched by SDB_MEMSIZE!)
        movem.l %d2-%d7/%a2-%a6, -(%sp)     | save callee-saved registers on private stack

        move.l  ROSCO_EFP_PROG_EXIT, %d0    | save original EFP_PROG_EXIT (0x00000490)
        move.l  %d0, saved_efp_exit
        lea.l   .prog_exit_return(%pc), %a1
        move.l  %a1, ROSCO_EFP_PROG_EXIT    | redirect EFP_PROG_EXIT back to xtui

        movec   %cacr, %d0
        or.l    #0x0808, %d0                | flush 68030 I/D caches
        movec   %d0, %cacr
        jmp     (%a0)                       | transfer control to loaded .BIN (_init)

.prog_exit_return:
        lea.l   private_stack_top - 44, %sp | point to saved registers on private stack
        movem.l (%sp)+, %d2-%d7/%a2-%a6     | restore callee-saved registers
        move.l  saved_efp_exit, %d0
        move.l  %d0, ROSCO_EFP_PROG_EXIT    | restore original EFP_PROG_EXIT
        move.l  saved_sp, %sp               | restore caller %sp
        move.l  saved_ret_addr, %a0         | jump to saved return address in xtui
        jmp     (%a0)

        .bss
        .align  4
saved_ret_addr:
        .long   0
saved_sp:
        .long   0
saved_efp_exit:
        .long   0
private_stack:
        .space  1024
private_stack_top:
