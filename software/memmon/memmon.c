#include <stdbool.h>
#include <stdint.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "debug.h"
#include "rosco_delay.h"
#include "mon_cmd.h"

#define LINE_BUF_SIZE 256
static char readline_buf[LINE_BUF_SIZE];

void kmain(void) {
    mon_state_t st;
    mon_init(&st);
    rdelay_calibrate();
    debug_init();

    uint32_t zero_cacr = 0;
    __asm__ volatile ("movec %0, %%cacr" : : "d"(zero_cacr));
    rdelay_calibrate();
    rdelay_ms(500);

    e68SetDisplayOpt(E68K_DISPLAY_PROMPT_OFF);
    e68SetEcho(true);
    mon_print_help();

    while (!st.quit_requested) {
        e68Print("030> ");
        uint16_t len = mon_readline(readline_buf, sizeof(readline_buf));
        if (len >= LINE_BUF_SIZE) len = LINE_BUF_SIZE - 1;
        readline_buf[len] = '\0';
        (void)mon_exec_line(&st, readline_buf);
    }
    e68Println("Exiting...");
}
