#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "irq.h"
#include "i2c.h"
#include "rosco_delay.h"
#include "rosco_rtc_ee.h"
#include "rosco_io_irq.h"

void cmd_irqtest(char *args) {
    (void)args;

    if (!check_exp_board()) return; 
    e68Print("Enabling DS1307 1Hz SQW output... ");
    if (!ds1307_set_sqw(true)) {
        e68Println("FAILED (DS1307 NACK at 0x68).");
        return;
    }
    e68Println("OK (1Hz active on SQW)");

    rio_irq2_enable();
    e68Println("Listening on IRQ2 (JP3 Pin 28) - press any key to stop...");

    uint32_t event_num = 0;
    uint32_t last_seen = rio_irq2_count();

    while (!mcCheckchar()) {
        rio_irq2_rearm();
        uint32_t cur = rio_irq2_count();
        if (cur != last_seen) {
            event_num++;
            e68Print("  [IRQ2 tick #0x");
            print_hex16((uint16_t)event_num);
            e68Println("]");

            rdelay_ms(600);
            rio_irq2_rearm();
            last_seen = rio_irq2_count();
        }
    }

    (void)mcReadchar();

    rio_irq2_disable();
    (void)ds1307_set_sqw(false);
    e68Println("IRQ2 test stopped & DS1307 SQW parked high.");
}

void cmd_btnirq(void) {
    (void)ds1307_set_sqw(false);
    if (!check_exp_board()) return; 
    rio_irq2_enable();

    e68Println("Button IRQ2 listener active (press button, or any key to stop)...");

    uint32_t event_num = 0;
    uint32_t last_seen = rio_irq2_count();

    while (!mcCheckchar()) {
        rio_irq2_rearm();
        uint32_t cur = rio_irq2_count();
        if (cur != last_seen) {
            if (rio_button_pressed()) {
                event_num++;
                e68Print("  [BUTTON PRESS #0x");
                print_hex16((uint16_t)event_num);
                e68Println("]");

                rdelay_ms(30);
                while (rio_button_pressed() && !mcCheckchar()) {
                    rdelay_ms(5);
                }
                rdelay_ms(30);
            }
            rio_irq2_rearm();
            last_seen = rio_irq2_count();
        }
    }

    (void)mcReadchar();

    rio_irq2_disable();
    e68Println("Button IRQ2 listener stopped.");
}
