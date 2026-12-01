#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "partest.h"
#include "rosco_delay.h"
#include "rosco_parallel.h"

static void print_bin8(uint8_t val) {
    print_char('[');
    for (int b = 7; b >= 0; b--) {
        print_char((val & (1U << b)) ? '1' : '0');
        if (b == 4) print_char(' ');
    }
    print_char(']');
}

void cmd_partest(char *args) {
    uint8_t probe = 0;
    if (!safe_read8(RPAR_IN_A_ADDR, &probe)) {
        e68Println("Parallel board not detected (BERR at 0x00F00051).");
        return;
    }

    uint32_t step_ms = 150;
    parse_hex(&args, &step_ms);
    if (step_ms == 0) step_ms = 150;

    rpar_init();
    e68Println("1) Walking-1 output sweep on Port A (74HCT574 @ 0x00F00053)...");

    for (uint8_t bit = 0; bit < 8; bit++) {
        uint8_t pat = (uint8_t)(1U << bit);
        rpar_write_a(pat);
        uint8_t in_val = rpar_read_a();

        e68Print("   OUT: 0x");
        print_hex8(pat);
        print_char(' ');
        print_bin8(pat);
        e68Print("  |  IN (0xF00051): 0x");
        print_hex8(in_val);
        print_char(' ');
        print_bin8(in_val);
        if (in_val == pat) {
            e68Print(" [LOOPBACK MATCH]");
        }
        e68Println("");

        rdelay_ms(step_ms);
        if (mcCheckchar()) {
            (void)mcReadchar();
            rpar_write_a(0x00);
            e68Println("Aborted.");
            return;
        }
    }

    rpar_write_a(0x00);
    e68Println("2) Live input monitor on Port A (0x00F00051) - press any key to stop...");

    uint8_t last_in = rpar_read_a();
    e68Print("   Initial IN: 0x");
    print_hex8(last_in);
    print_char(' ');
    print_bin8(last_in);
    e68Println("");

    while (!mcCheckchar()) {
        uint8_t cur_in = rpar_read_a();
        if (cur_in != last_in) {
            e68Print("   Change  IN: 0x");
            print_hex8(cur_in);
            print_char(' ');
            print_bin8(cur_in);
            e68Println("");
            last_in = cur_in;
        }
        rdelay_ms(10);
    }

    (void)mcReadchar();
    e68Println("Parallel test stopped.");
}
