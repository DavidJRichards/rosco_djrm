#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "../common/mem_map.h"
#include "../common/rosco_args.h"

int kmain(void) {
    uint32_t sp = 0;
    __asm__ volatile("move.l %%sp, %0" : "=d"(sp));

    volatile uint32_t *raw = (volatile uint32_t *)ROSCO_ARGS_ADDR;
    uint32_t raw_snap[4] = {raw[0], raw[1], raw[2], raw[3]};
    uint32_t efp_exit = *(volatile uint32_t *)ROSCO_EFP_PROG_EXIT;

    int argc = 0;
    char **argv = NULL;
    bool got_args = rosco_get_args(&argc, &argv);

    printf("\r\n=== rosco_m68k Argument & Exit Diagnostic ===\r\n");
    printf("SP          = 0x%08lX\r\n", (unsigned long)sp);
    printf("EFP_EXIT    = 0x%08lX (at 0x%08lX)\r\n", (unsigned long)efp_exit, (unsigned long)ROSCO_EFP_PROG_EXIT);
    printf("ARGS_ADDR   = 0x%08lX -> %08lX %08lX %08lX %08lX\r\n", (unsigned long)ROSCO_ARGS_ADDR,
           (unsigned long)raw_snap[0], (unsigned long)raw_snap[1], (unsigned long)raw_snap[2],
           (unsigned long)raw_snap[3]);

    if (got_args) {
        printf("rosco_get_args: OK (argc = %d)\r\n", argc);
        for (int i = 0; i < argc; i++) {
            printf("  argv[%d] (@0x%08lX) = \"%s\"\r\n", i, (unsigned long)(uintptr_t)argv[i],
                   argv[i] ? argv[i] : "(null)");
        }
    } else {
        printf("rosco_get_args: NONE (magic=0x%08lX)\r\n", (unsigned long)raw_snap[0]);
    }

    printf("Press any key to return...\r\n");
    (void)mcInputchar();
    return 0;
}
