#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <machine.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "rosco_io_irq.h"
#include "rosco_parallel.h"
#include "rosco_log.h"
#include "logger.h"

#define DUART_OPR_SET   ((volatile uint8_t *)0x00F0001D)
#define DUART_OPR_CLR   ((volatile uint8_t *)0x00F0001F)
#define RED_LED_MASK    0x08

#define RED_LED_ON()    (*DUART_OPR_SET = RED_LED_MASK)
#define RED_LED_OFF()   (*DUART_OPR_CLR = RED_LED_MASK)

static void log_str(const char *s) {
    while (*s) print_char(*s++);
}

static void print_dec_u16(uint16_t v) {
    char buf[8];
    int i = 0;
    if (v == 0) { print_char('0'); return; }
    while (v > 0) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) print_char(buf[--i]);
}

static void print_dec2(uint8_t v) {
    print_char((char)('0' + ((v / 10) % 10)));
    print_char((char)('0' + (v % 10)));
}

static void print_dec3(uint16_t v) {
    print_char((char)('0' + ((v / 100) % 10)));
    print_char((char)('0' + ((v / 10) % 10)));
    print_char((char)('0' + (v % 10)));
}

static void print_temp_tenths(int16_t t) {
    if (t < 0) { print_char('-'); t = (int16_t)(-t); }
    print_dec_u16((uint16_t)(t / 10));
    print_char('.');
    print_char((char)('0' + (t % 10)));
    log_str(" C");
}

static void update_leds(uint16_t count, bool count_mode) {
    rpar_write_a(count_mode ? (uint8_t)(count & 0xFF) : rpar_read_a());
}

static bool log_sample(uint16_t *count, uint8_t trig, bool count_mode) {
    if (*count >= RLOG_MAX_RECS) {
        e68Println("  [WARN] EEPROM log full (408/408). Press [c] to clear.");
        return false;
    }

    ds1307_time_t now;
    if (!ds1307_get_time(&now)) {
        e68Println("  [ERR] DS1307 RTC read failed");
        return false;
    }

    int16_t temp_tenths = 0;
    if (!ds18b20_read_temp_tenths(&temp_tenths)) {
        e68Println("  [ERR] DS18B20 read failed");
        return false;
    }

    rlog_record_t rec = {
        now.year, now.month, now.day,
        now.hours, now.minutes, now.seconds,
        temp_tenths, rpar_read_a(), trig
    };

    RED_LED_OFF();
    bool ok = rlog_append(count, &rec);
    RED_LED_ON();
    update_leds(*count, count_mode);

    if (!ok) {
        e68Println("  [ERR] 24C32 EEPROM write failed");
        return false;
    }

    uint16_t ee_addr = (uint16_t)(RLOG_DATA_BASE + ((*count - 1) * RLOG_REC_SIZE));
    log_str("[#"); print_dec3(*count);
    log_str(" | "); log_str(rlog_trigger_name(trig));
    log_str("] 20"); print_dec2(rec.year);
    print_char('-'); print_dec2(rec.month);
    print_char('-'); print_dec2(rec.day);
    print_char(' '); print_dec2(rec.hours);
    print_char(':'); print_dec2(rec.minutes);
    print_char(':'); print_dec2(rec.seconds);
    log_str(" | "); print_temp_tenths(rec.temp_tenths);
    log_str(" | SW=0x"); print_hex8(rec.switches);
    log_str(" (Slot "); print_dec3(*count);
    log_str(" @ 0x"); print_hex16(ee_addr);
    e68Println(")");
    return true;
}

static void dump_records(uint16_t count, bool csv_mode) {
    if (count == 0) {
        e68Println("  (EEPROM log is empty)");
        return;
    }
    if (csv_mode) {
        e68Println("--- BEGIN CSV ---");
        e68Println("record,trigger,timestamp,temp_c,switches_hex");
    } else {
        e68Println("--- Stored 24C32 EEPROM Records ---");
    }

    rlog_record_t rec;
    for (uint16_t idx = 0; idx < count; idx++) {
        if (!rlog_read_record(idx, &rec)) continue;

        int16_t t = rec.temp_tenths;
        if (csv_mode) {
            print_dec_u16(idx + 1); print_char(',');
            log_str(rlog_trigger_name(rec.trigger)); print_char(',');
            log_str("20"); print_dec2(rec.year); print_char('-');
            print_dec2(rec.month); print_char('-'); print_dec2(rec.day);
            print_char(' '); print_dec2(rec.hours); print_char(':');
            print_dec2(rec.minutes); print_char(':'); print_dec2(rec.seconds);
            print_char(',');
            if (t < 0) { print_char('-'); t = (int16_t)(-t); }
            print_dec_u16((uint16_t)(t / 10)); print_char('.');
            print_char((char)('0' + (t % 10)));
            log_str(",0x"); print_hex8(rec.switches);
            e68Println("");
        } else {
            log_str("  #"); print_dec3(idx + 1);
            log_str(" ["); log_str(rlog_trigger_name(rec.trigger));
            log_str("] 20"); print_dec2(rec.year); print_char('-');
            print_dec2(rec.month); print_char('-'); print_dec2(rec.day);
            print_char(' '); print_dec2(rec.hours); print_char(':');
            print_dec2(rec.minutes); print_char(':'); print_dec2(rec.seconds);
            log_str(" | "); print_temp_tenths(t);
            log_str(" | SW=0x"); print_hex8(rec.switches);
            e68Println("");
        }
    }
    if (csv_mode) e68Println("--- END CSV ---");
}

void cmd_logger(void) {
    static const uint16_t presets[] = { 2, 5, 10, 30, 60, 300 };
    uint8_t preset_idx = 2;
    uint16_t period_sec = 10;
    uint16_t record_count = 0;
    bool led_count_mode = false;
    bool log_on_sw = true;

    rpar_init();
    ri2c_init();
    ds1307_set_sqw(true);
    rio_irq2_enable();
    rio_irq2_rearm();

    uint8_t sw_prev = rpar_read_a();
    update_leds(0, led_count_mode);
    rlog_load_config(&record_count, &period_sec);
    update_leds(record_count, led_count_mode);

    e68Println("\r\n======================================================");
    e68Println(" rosco_m68k Classic v2 (68030) Multi-Bus Data Logger");
    e68Println("======================================================");

    uint8_t rom[8];
    if (ds18b20_read_rom(rom)) {
        log_str("1-Wire DS18B20 ROM: ");
        for (int i = 0; i < 8; i++) { print_hex8(rom[i]); print_char(' '); }
        e68Println("[CRC OK]");
    } else {
        e68Println("1-Wire DS18B20: Not detected on Pin 23");
    }

    log_str("Parallel Port A   : Initial Switches IN_A = 0x");
    print_hex8(sw_prev);
    e68Println("");

    log_str("24C32 EEPROM Log  : ");
    print_dec_u16(record_count);
    log_str(" / 408 slots | Period: ");
    print_dec_u16(period_sec);
    e68Println(" seconds");
    e68Println("Keys: [m] Manual  [+] +5s  [-] -5s  [p] Preset  [l] LED mode");
    e68Println("      [s] SW trigger  [d] Dump  [e] CSV  [c] Clear  [q] Quit");

    RED_LED_ON();
    (void)log_sample(&record_count, RLOG_TRIG_BOOT, led_count_mode);

    rio_irq2_rearm();
    uint32_t last_irq2 = rio_irq2_count();
    uint32_t sec_accum = 0;
    bool prev_btn = rio_button_pressed();

    while (true) {
        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q') {
                rio_irq2_disable();
                RED_LED_OFF();
                e68Println("Exiting logger -> returning to 030> monitor.");
                return;
            } else if (ch == 'm' || ch == 'M' || ch == ' ') {
                (void)log_sample(&record_count, RLOG_TRIG_MANUAL, led_count_mode);
            } else if (ch == '+') {
                period_sec += 5;
                sec_accum = 0;
                (void)rlog_save_period(period_sec);
                log_str("  Period: "); print_dec_u16(period_sec); e68Println("s");
            } else if (ch == '-') {
                if (period_sec > 2) period_sec = (period_sec > 6) ? (period_sec - 5) : 2;
                sec_accum = 0;
                (void)rlog_save_period(period_sec);
                log_str("  Period: "); print_dec_u16(period_sec); e68Println("s");
            } else if (ch == 'p' || ch == 'P') {
                preset_idx = (uint8_t)((preset_idx + 1) % 6);
                period_sec = presets[preset_idx];
                sec_accum = 0;
                (void)rlog_save_period(period_sec);
                log_str("  Preset period: "); print_dec_u16(period_sec); e68Println("s");
            } else if (ch == 'l' || ch == 'L') {
                led_count_mode = !led_count_mode;
                update_leds(record_count, led_count_mode);
                e68Println(led_count_mode ? "  LEDs: Record Count" : "  LEDs: Switch Mirror");
            } else if (ch == 's' || ch == 'S') {
                log_on_sw = !log_on_sw;
                e68Println(log_on_sw ? "  Switch-change trigger: ON" : "  Switch-change trigger: OFF");
            } else if (ch == 'd' || ch == 'D') {
                dump_records(record_count, false);
            } else if (ch == 'e' || ch == 'E') {
                dump_records(record_count, true);
            } else if (ch == 'c' || ch == 'C') {
                record_count = 0;
                (void)rlog_save_count(0);
                update_leds(0, led_count_mode);
                e68Println("  EEPROM log cleared (0 / 408).");
            }
        }

        uint8_t sw_now = rpar_read_a();
        if (sw_now != sw_prev) {
            sw_prev = sw_now;
            update_leds(record_count, led_count_mode);
            if (log_on_sw) {
                (void)log_sample(&record_count, RLOG_TRIG_SWITCH, led_count_mode);
            }
        }

        bool btn_now = rio_button_pressed();
        if (btn_now && !prev_btn) {
            rdelay_ms(30);
            if (rio_button_pressed()) {
                (void)log_sample(&record_count, RLOG_TRIG_BUTTON, led_count_mode);
            }
        }
        prev_btn = btn_now;

        rio_irq2_rearm();
        uint32_t cur_irq2 = rio_irq2_count();
        if (cur_irq2 != last_irq2) {
            rdelay_ms(550);
            rio_irq2_rearm();
            last_irq2 = rio_irq2_count();
            sec_accum++;
            if (sec_accum >= period_sec) {
                sec_accum = 0;
                (void)log_sample(&record_count, RLOG_TRIG_TIMER, led_count_mode);
            }
        }

        rdelay_ms(20);
    }
}
