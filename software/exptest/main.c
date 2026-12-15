#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "rosco_io_irq.h"
#include "rosco_delay.h"
#include "rosco_parallel.h"
#include "rosco_log.h"

#define RTC_IRQ_CNT_PTR ((volatile uint32_t *)0x000003F4UL)
#define SYS_TICK_100HZ  ((volatile uint32_t *)0x0000040CUL)

#define ROM_BUF_LEN     8
#define NUM_PRESETS     6

static bool tsr_rtc_active(void) {
    uint32_t c0 = *RTC_IRQ_CNT_PTR;
    uint32_t t0 = *SYS_TICK_100HZ;
    while ((uint32_t)(*SYS_TICK_100HZ - t0) < 115UL) {
        if (*RTC_IRQ_CNT_PTR != c0) {
            return true;
        }
    }
    return false;
}

static void delay_ms(uint32_t ms) {
    rdelay_ms(ms);
}

static void update_parallel_leds(bool mirror_switches, uint16_t record_count) {
    rpar_write_a(mirror_switches ? rpar_read_a() : (uint8_t)(record_count & 0xFF));
}

static bool log_sample_to_eeprom(uint16_t *count, uint8_t trig_code, bool mirror_switches) {
    ds1307_time_t now;
    int16_t temp_tenths = 0;

    if (!ds1307_get_time(&now)) {
        printf("  [ERR] DS1307 RTC read failed\r\n");
        return false;
    }
    if (!ds18b20_read_temp_tenths(&temp_tenths)) {
        printf("  [ERR] DS18B20 read failed\r\n");
        return false;
    }

    rlog_record_t rec = {
        now.year, now.month, now.day,
        now.hours, now.minutes, now.seconds,
        temp_tenths, rpar_read_a(), trig_code
    };

    rpar_write_a((uint8_t)~rpar_get_shadow_a());

    uint16_t slot = (uint16_t)(*count % RLOG_MAX_RECS);
    uint16_t addr = (uint16_t)(RLOG_DATA_BASE + (slot * RLOG_REC_SIZE));
    bool ok = rlog_append(count, &rec);

    delay_ms(40);
    update_parallel_leds(mirror_switches, *count);

    if (!ok) {
        printf("  [ERR] 24C32 write failed at 0x%04X\r\n", addr);
        return false;
    }

    int16_t whole = (int16_t)(temp_tenths / 10);
    int16_t frac  = (int16_t)(temp_tenths < 0 ? -(temp_tenths % 10) : (temp_tenths % 10));

    printf("[#%03u | %-6s] 20%02u-%02u-%02u %02u:%02u:%02u | %d.%d C | SW=0x%02X (Slot %03u @ 0x%04X)\r\n",
           *count, rlog_trigger_name(trig_code),
           rec.year, rec.month, rec.day,
           rec.hours, rec.minutes, rec.seconds,
           whole, frac, rec.switches, slot + 1, addr);
    return true;
}

static void dump_eeprom_log(uint16_t count) {
    uint16_t shown = (count > RLOG_MAX_RECS) ? RLOG_MAX_RECS : count;
    printf("\r\n--- Stored 24C32 4KB EEPROM Log (%u / %u slots used) ---\r\n",
           shown, RLOG_MAX_RECS);
    if (shown == 0) {
        printf("  (No records stored yet)\r\n");
        return;
    }

    rlog_record_t rec;
    for (uint16_t idx = 0; idx < shown; idx++) {
        if (!rlog_read_record(idx, &rec)) continue;
        int16_t whole = (int16_t)(rec.temp_tenths / 10);
        int16_t frac  = (int16_t)(rec.temp_tenths < 0 ? -(rec.temp_tenths % 10) : (rec.temp_tenths % 10));

        printf("  Slot %03u [%-6s]: 20%02u-%02u-%02u %02u:%02u:%02u | %d.%d C | SW=0x%02X\r\n",
               idx + 1, rlog_trigger_name(rec.trigger),
               rec.year, rec.month, rec.day,
               rec.hours, rec.minutes, rec.seconds,
               whole, frac, rec.switches);
    }
    printf("--------------------------------------------------------------------\r\n\r\n");
}

static void export_eeprom_csv(uint16_t count) {
    uint16_t shown = (count > RLOG_MAX_RECS) ? RLOG_MAX_RECS : count;
    printf("\r\n--- BEGIN CSV ---\r\n");
    printf("slot,source,timestamp,temp_c,switches_hex\r\n");

    rlog_record_t rec;
    for (uint16_t idx = 0; idx < shown; idx++) {
        if (!rlog_read_record(idx, &rec)) continue;
        int16_t whole = (int16_t)(rec.temp_tenths / 10);
        int16_t frac  = (int16_t)(rec.temp_tenths < 0 ? -(rec.temp_tenths % 10) : (rec.temp_tenths % 10));

        printf("%u,%s,20%02u-%02u-%02u %02u:%02u:%02u,%d.%d,0x%02X\r\n",
               idx + 1, rlog_trigger_name(rec.trigger),
               rec.year, rec.month, rec.day,
               rec.hours, rec.minutes, rec.seconds,
               whole, frac, rec.switches);
    }
    printf("--- END CSV ---\r\n\r\n");
}

void kmain(void) {
    uint32_t zero_cacr = 0;
    __asm__ volatile ("movec %0, %%cacr" : : "d"(zero_cacr));

    rdelay_calibrate();
    
    rdelay_ms(500);

    *(volatile uint8_t *)0x00F0001BUL = 0x00; /* Configure OP3 (Red LED) as GPIO output */

    uint8_t rom[ROM_BUF_LEN];
    int16_t temp_tenths = 0;
    uint16_t saved_sr;
    __asm__ volatile ("move.w %%sr, %0\n\tori.w #0x0700, %%sr" : "=d"(saved_sr) : : "cc");
    bool rom_ok  = ds18b20_read_rom(rom);
    bool temp_ok = ds18b20_read_temp_tenths(&temp_tenths);
    __asm__ volatile ("move.w %0, %%sr" : : "d"(saved_sr) : "cc");
    printf("\r\n======================================================\r\n");
    printf(" rosco_m68k Classic v2 (68030) Multi-Bus Data Logger\r\n");
    printf("======================================================\r\n");
    printf("Clock scale: %lu (x16)\r\n", rdelay_scale_x16);

    if (rom_ok) {
        printf("1-Wire DS18B20 ROM: %02X %02X %02X %02X %02X %02X %02X %02X [CRC OK]\r\n",
               *(rom + 0), *(rom + 1), *(rom + 2), *(rom + 3),
               *(rom + 4), *(rom + 5), *(rom + 6), *(rom + 7));
    } else {
        printf("1-Wire DS18B20: Not detected on Pin 23\r\n");
    }

    if (temp_ok) {
        int16_t whole = (int16_t)(temp_tenths / 10);
        int16_t frac  = (int16_t)(temp_tenths < 0 ? -(temp_tenths % 10) : (temp_tenths % 10));
        printf("1-Wire DS18B20 Temp: %d.%d C\r\n", whole, frac);
    } else {
        printf("1-Wire DS18B20 Temp: Read failed\r\n");
    }

    temp_ok=temp_ok;
    rom_ok=rom_ok;
    
    ri2c_init();
    rpar_init();
    uint8_t sw_init = rpar_read_a();
    rpar_write_a(sw_init);
    printf("Parallel Port A   : Initial Switches IN_A = 0x%02X\r\n", sw_init);
//    uint8_t rom[ROM_BUF_LEN];
    if (ds18b20_read_rom(rom)) {
        printf("1-Wire DS18B20 ROM: %02X %02X %02X %02X %02X %02X %02X %02X [CRC OK]\r\n",
               *(rom + 0), *(rom + 1), *(rom + 2), *(rom + 3),
               *(rom + 4), *(rom + 5), *(rom + 6), *(rom + 7));
    } else {
        printf("1-Wire DS18B20: Not detected on Pin 23\r\n");
    }

    uint16_t record_count = 0;
    uint16_t period_s = RLOG_DEFAULT_PERIOD;
    rlog_load_config(&record_count, &period_s);
    printf("24C32 EEPROM Log  : %u / %u slots | Period: %u seconds\r\n",
           (record_count > RLOG_MAX_RECS) ? RLOG_MAX_RECS : record_count,
           RLOG_MAX_RECS, period_s);

    if (!ds1307_set_sqw(true)) {
        printf("[WARN] DS1307 SQW enable failed\r\n");
    }
    if (!ds1307_set_sqw(true)) {
        printf("[WARN] DS1307 SQW enable failed\r\n");
    }

    bool use_tsr_rtc = tsr_rtc_active();
    printf("RTC Timer Source  : %s\r\n",
           use_tsr_rtc ? "Resident 1Hz IRQ2 Counter (0x000003F4)"
                       : "100Hz System Tick Fallback (0x0000040C)");

    bool mirror_switches = true;
    bool log_on_switch   = false;
    uint8_t last_sw      = sw_init;
    bool prev_btn        = rio_button_pressed();

    printf("\r\nControls:\r\n");
    printf("  - Auto-logs every %u seconds\r\n", period_s);
    printf("  - Press Board Button (Pin 11) for immediate sample\r\n");
    printf("  - Keys: [+] +5s  [-] -5s  [p] Preset (2/5/10/30/60/300s)\r\n");
    printf("          [l] LED mode (Switch Mirror / Record Count)\r\n");
    printf("          [s] Toggle auto-log on switch change\r\n");
    printf("          [d] Dump log  [e] Export CSV  [c] Clear log  [q] Quit\r\n\r\n");

    (void)log_sample_to_eeprom(&record_count, RLOG_TRIG_BOOT, mirror_switches);

    const uint16_t presets[NUM_PRESETS] = { 2, 5, 10, 30, 60, 300 };
    uint8_t preset_idx = 2;

    uint32_t last_sec = use_tsr_rtc ? *RTC_IRQ_CNT_PTR : (*SYS_TICK_100HZ / 100UL);
    uint32_t sec_accum = 0;

    while (true) {
        uint8_t cur_sw = rpar_read_a();
        if (cur_sw != last_sw) {
            last_sw = cur_sw;
            update_parallel_leds(mirror_switches, record_count);
            if (log_on_switch) {
                (void)log_sample_to_eeprom(&record_count, RLOG_TRIG_SWITCH, mirror_switches);
            }
        }

        bool btn_now = rio_button_pressed();
        if (btn_now && !prev_btn) {
            delay_ms(30);
            if (rio_button_pressed()) {
                (void)log_sample_to_eeprom(&record_count, RLOG_TRIG_BUTTON, mirror_switches);
                sec_accum = 0;
            }
        }
        prev_btn = btn_now;

        uint32_t cur_sec = use_tsr_rtc ? *RTC_IRQ_CNT_PTR : (*SYS_TICK_100HZ / 100UL);
        if (cur_sec != last_sec) {
            uint32_t delta = cur_sec - last_sec;
            last_sec = cur_sec;
            sec_accum += delta;
            if (sec_accum >= period_s) {
                sec_accum = 0;
                (void)log_sample_to_eeprom(&record_count, RLOG_TRIG_TIMER, mirror_switches);
            }
        }

        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == '+' || ch == '=') {
                period_s = (period_s < 3600) ? (uint16_t)(period_s + 5) : 3600;
                sec_accum = 0;
                rlog_save_period(period_s);
                printf("Logging period set to %u seconds (saved to EEPROM).\r\n", period_s);
            } else if (ch == '-' || ch == '_') {
                period_s = (period_s > 5) ? (uint16_t)(period_s - 5) : 1;
                sec_accum = 0;
                rlog_save_period(period_s);
                printf("Logging period set to %u seconds (saved to EEPROM).\r\n", period_s);
            } else if (ch == 'p' || ch == 'P') {
                preset_idx = (uint8_t)((preset_idx + 1) % NUM_PRESETS);
                period_s = *(presets + preset_idx);
                sec_accum = 0;
                rlog_save_period(period_s);
                printf("Logging period preset: %u seconds (saved to EEPROM).\r\n", period_s);
            } else if (ch == 'l' || ch == 'L') {
                mirror_switches = !mirror_switches;
                update_parallel_leds(mirror_switches, record_count);
                printf("LED display mode: %s\r\n",
                       mirror_switches ? "Mirror Switches (74HCT541 -> 74HCT574)"
                                       : "Binary Record Counter");
            } else if (ch == 's' || ch == 'S') {
                log_on_switch = !log_on_switch;
                printf("Auto-log on switch change: %s\r\n", log_on_switch ? "ENABLED" : "DISABLED");
            } else if (ch == 'd' || ch == 'D') {
                dump_eeprom_log(record_count);
            } else if (ch == 'e' || ch == 'E') {
                export_eeprom_csv(record_count);
            } else if (ch == 'c' || ch == 'C') {
                record_count = 0;
                rlog_save_count(0);
                update_parallel_leds(mirror_switches, record_count);
                printf("EEPROM log counter reset to 0.\r\n");
            } else if (ch == 'q' || ch == 'Q') {
                break;
            }
        }
    }

    rio_irq2_disable();
    (void)ds1307_set_sqw(false);
    rpar_write_a(0x00);
    printf("\r\nLogger stopped cleanly & SQW parked high.\r\n");
}
