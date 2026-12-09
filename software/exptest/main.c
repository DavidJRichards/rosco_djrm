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

/* Onboard MC68681/XR68C681 DUART Red LED (OP3 = 0x08) */
#define DUART_OPR_SET   ((volatile uint8_t *)0x00F0001D)
#define DUART_OPR_CLR   ((volatile uint8_t *)0x00F0001F)
#define RED_LED_MASK    0x08
#define RED_LED_ON()    (*DUART_OPR_SET = RED_LED_MASK)
#define RED_LED_OFF()   (*DUART_OPR_CLR = RED_LED_MASK)

/* 24C32 4KB EEPROM Layout (4,096 bytes total: 0x0000..0x0FFF):
 *   0x0000..0x0001 : Magic header ('R', '2' for 10-byte v2 records)
 *   0x0002..0x0003 : Total stored record count (big-endian uint16_t)
 *   0x0004..0x0005 : Configured logging period in seconds (big-endian uint16_t)
 *   0x0008..0x0FF7 : 408 records x 10 bytes each (4,080 bytes)
 *     [0..5] YY, MM, DD, HH, MM, SS
 *     [6..7] Temperature in tenths of deg C (big-endian int16_t)
 *     [8]    Parallel Port A switch state (74HCT541 @ 0x00F00051)
 *     [9]    Trigger source (0=BOOT, 1=TIMER, 2=BUTTON, 3=SWITCH)
 */
#define EE_MAGIC_0      0x52  /* 'R' */
#define EE_MAGIC_1      0x32  /* '2' */
#define EE_HDR_ADDR     0x0000
#define EE_DATA_BASE    0x0008
#define EE_MAX_RECORDS  408
#define DEFAULT_PERIOD  10

#define ROM_BUF_LEN     8
#define HDR_BUF_LEN     6
#define REC_BUF_LEN     10
#define NUM_PRESETS     6

enum {
    TRIG_BOOT   = 0,
    TRIG_TIMER  = 1,
    TRIG_BUTTON = 2,
    TRIG_SWITCH = 3
};

static const char *trigger_name(uint8_t code) {
    switch (code) {
        case TRIG_BOOT:   return "BOOT";
        case TRIG_TIMER:  return "TIMER";
        case TRIG_BUTTON: return "BUTTON";
        case TRIG_SWITCH: return "SWITCH";
        default:          return "UNKNOWN";
    }
}

static void delay_ms(uint32_t ms) {
    rdelay_ms(ms);
}

static void update_parallel_leds(bool mirror_switches, uint16_t record_count) {
    if (mirror_switches) {
        rpar_write_a(rpar_read_a());
    } else {
        rpar_write_a((uint8_t)(record_count & 0xFF));
    }
}

static void eeprom_load_config(uint16_t *count, uint16_t *period_s) {
    uint8_t hdr[HDR_BUF_LEN];
    if (!ee24_read_bytes(EE_HDR_ADDR, hdr, HDR_BUF_LEN)) {
        *count = 0;
        *period_s = DEFAULT_PERIOD;
        return;
    }

    if (*(hdr + 0) != EE_MAGIC_0 || *(hdr + 1) != EE_MAGIC_1) {
        (void)ee24_write_byte(0x0000, EE_MAGIC_0);
        (void)ee24_write_byte(0x0001, EE_MAGIC_1);
        (void)ee24_write_byte(0x0002, 0x00);
        (void)ee24_write_byte(0x0003, 0x00);
        (void)ee24_write_byte(0x0004, (uint8_t)(DEFAULT_PERIOD >> 8));
        (void)ee24_write_byte(0x0005, (uint8_t)(DEFAULT_PERIOD & 0xFF));
        *count = 0;
        *period_s = DEFAULT_PERIOD;
        return;
    }

    *count = (uint16_t)(((uint16_t)(*(hdr + 2)) << 8) | *(hdr + 3));
    uint16_t p = (uint16_t)(((uint16_t)(*(hdr + 4)) << 8) | *(hdr + 5));
    *period_s = (p >= 1 && p <= 3600) ? p : DEFAULT_PERIOD;
}

static void eeprom_save_count(uint16_t count) {
    (void)ee24_write_byte(0x0002, (uint8_t)(count >> 8));
    (void)ee24_write_byte(0x0003, (uint8_t)(count & 0xFF));
}

static void eeprom_save_period(uint16_t period_s) {
    (void)ee24_write_byte(0x0004, (uint8_t)(period_s >> 8));
    (void)ee24_write_byte(0x0005, (uint8_t)(period_s & 0xFF));
}

static bool log_sample_to_eeprom(uint16_t *count, uint8_t trig_code, bool mirror_switches) {
    ds1307_time_t now;
    int16_t temp_tenths = 0;

    if (!ds1307_get_time(&now)) {
        printf("  [ERR] DS1307 RTC read failed\r\n");
        return false;
    }
#if 1
    rio_irq2_disable();
    bool ok = ds18b20_read_temp_tenths(&temp_tenths);
    rio_irq2_enable();
    if (!ok) {
        printf("  [ERR] DS18B20 read failed\r\n");
        return false;
    }
#else
    if (!ds18b20_read_temp_tenths(&temp_tenths)) {
        printf("  [ERR] DS18B20 read failed\r\n");
        return false;
    }
#endif
    uint8_t sw_val = rpar_read_a();

    /* Pulse Red LED OFF & invert parallel LEDs briefly during EEPROM write */
    RED_LED_OFF();
    rpar_write_a((uint8_t)~rpar_get_shadow_a());

    uint16_t slot = (uint16_t)(*count % EE_MAX_RECORDS);
    uint16_t addr = (uint16_t)(EE_DATA_BASE + (slot * REC_BUF_LEN));

    uint8_t rec[REC_BUF_LEN];
    *(rec + 0) = now.year;
    *(rec + 1) = now.month;
    *(rec + 2) = now.day;
    *(rec + 3) = now.hours;
    *(rec + 4) = now.minutes;
    *(rec + 5) = now.seconds;
    *(rec + 6) = (uint8_t)((uint16_t)temp_tenths >> 8);
    *(rec + 7) = (uint8_t)((uint16_t)temp_tenths & 0xFF);
    *(rec + 8) = sw_val;
    *(rec + 9) = trig_code;

    for (uint16_t i = 0; i < REC_BUF_LEN; i++) {
        if (!ee24_write_byte((uint16_t)(addr + i), *(rec + i))) {
            RED_LED_ON();
            update_parallel_leds(mirror_switches, *count);
            printf("  [ERR] 24C32 write failed at 0x%04X\r\n", addr + i);
            return false;
        }
    }

    (*count)++;
    eeprom_save_count(*count);
    delay_ms(40);
    RED_LED_ON();
    update_parallel_leds(mirror_switches, *count);

    int16_t whole = (int16_t)(temp_tenths / 10);
    int16_t frac  = (int16_t)(temp_tenths < 0 ? -(temp_tenths % 10) : (temp_tenths % 10));

    printf("[#%03u | %-6s] 20%02u-%02u-%02u %02u:%02u:%02u | %d.%d C | SW=0x%02X (Slot %03u @ 0x%04X)\r\n",
           *count, trigger_name(trig_code),
           now.year, now.month, now.day,
           now.hours, now.minutes, now.seconds,
           whole, frac, sw_val, slot + 1, addr);
    return true;
}
// cut
static void dump_eeprom_log(uint16_t count) {
    uint16_t shown = (count > EE_MAX_RECORDS) ? EE_MAX_RECORDS : count;
    printf("\r\n--- Stored 24C32 4KB EEPROM Log (%u / %u slots used) ---\r\n",
           shown, EE_MAX_RECORDS);
    if (shown == 0) {
        printf("  (No records stored yet)\r\n");
        return;
    }

    uint8_t rec[REC_BUF_LEN];
    for (uint16_t idx = 0; idx < shown; idx++) {
        uint16_t addr = (uint16_t)(EE_DATA_BASE + (idx * REC_BUF_LEN));
        if (!ee24_read_bytes(addr, rec, REC_BUF_LEN)) {
            printf("  [ERR] Read failed at 0x%04X\r\n", addr);
            break;
        }
        if (*(rec + 0) == 0xFF) {
            continue;
        }
        int16_t t = (int16_t)(((uint16_t)(*(rec + 6)) << 8) | *(rec + 7));
        int16_t whole = (int16_t)(t / 10);
        int16_t frac  = (int16_t)(t < 0 ? -(t % 10) : (t % 10));

        printf("  Slot %03u [%-6s]: 20%02u-%02u-%02u %02u:%02u:%02u | %d.%d C | SW=0x%02X\r\n",
               idx + 1, trigger_name(*(rec + 9)),
               *(rec + 0), *(rec + 1), *(rec + 2),
               *(rec + 3), *(rec + 4), *(rec + 5),
               whole, frac, *(rec + 8));
    }
    printf("--------------------------------------------------------------------\r\n\r\n");
}

static void export_eeprom_csv(uint16_t count) {
    uint16_t shown = (count > EE_MAX_RECORDS) ? EE_MAX_RECORDS : count;
    printf("\r\n--- BEGIN CSV ---\r\n");
    printf("slot,source,timestamp,temp_c,switches_hex\r\n");

    uint8_t rec[REC_BUF_LEN];
    for (uint16_t idx = 0; idx < shown; idx++) {
        uint16_t addr = (uint16_t)(EE_DATA_BASE + (idx * REC_BUF_LEN));
        if (!ee24_read_bytes(addr, rec, REC_BUF_LEN)) {
            break;
        }
        if (*(rec + 0) == 0xFF) {
            continue;
        }
        int16_t t = (int16_t)(((uint16_t)(*(rec + 6)) << 8) | *(rec + 7));
        int16_t whole = (int16_t)(t / 10);
        int16_t frac  = (int16_t)(t < 0 ? -(t % 10) : (t % 10));

        printf("%u,%s,20%02u-%02u-%02u %02u:%02u:%02u,%d.%d,0x%02X\r\n",
               idx + 1, trigger_name(*(rec + 9)),
               *(rec + 0), *(rec + 1), *(rec + 2),
               *(rec + 3), *(rec + 4), *(rec + 5),
               whole, frac, *(rec + 8));
    }
    printf("--- END CSV ---\r\n\r\n");
}

void kmain(void) {
    uint32_t zero_cacr = 0;
    __asm__ volatile ("movec %0, %%cacr" : : "d"(zero_cacr));

    rdelay_calibrate();
    
    rdelay_ms(500);
    RED_LED_ON();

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
    uint16_t period_s = DEFAULT_PERIOD;
    eeprom_load_config(&record_count, &period_s);
    printf("24C32 EEPROM Log  : %u / %u slots | Period: %u seconds\r\n",
           (record_count > EE_MAX_RECORDS) ? EE_MAX_RECORDS : record_count,
           EE_MAX_RECORDS, period_s);

    if (!ds1307_set_sqw(true)) {
        printf("[WARN] DS1307 SQW enable failed\r\n");
    }
    rio_irq2_enable();

    bool mirror_switches = true;
    bool log_on_switch   = false;
    uint8_t last_sw      = sw_init;

    printf("\r\nControls:\r\n");
    printf("  - Auto-logs every %u seconds via DS1307 1Hz IRQ2\r\n", period_s);
    printf("  - Press Board Button (Pin 11) for immediate sample\r\n");
    printf("  - Keys: [+] +5s  [-] -5s  [p] Preset (2/5/10/30/60/300s)\r\n");
    printf("          [l] LED mode (Switch Mirror / Record Count)\r\n");
    printf("          [s] Toggle auto-log on switch change\r\n");
    printf("          [d] Dump log  [e] Export CSV  [c] Clear log  [q] Quit\r\n\r\n");

    (void)log_sample_to_eeprom(&record_count, TRIG_BOOT, mirror_switches);

    const uint16_t presets[NUM_PRESETS] = { 2, 5, 10, 30, 60, 300 };
    uint8_t preset_idx = 2;

    uint32_t last_irq = rio_irq2_count();
    uint32_t sec_accum = 0;

    while (true) {
        rio_irq2_rearm();

        uint8_t cur_sw = rpar_read_a();
        if (cur_sw != last_sw) {
            last_sw = cur_sw;
            update_parallel_leds(mirror_switches, record_count);
            if (log_on_switch) {
                (void)log_sample_to_eeprom(&record_count, TRIG_SWITCH, mirror_switches);
            }
        }

        uint32_t cur_irq = rio_irq2_count();
        if (cur_irq != last_irq) {
            bool logged = false;
            if (rio_button_pressed()) {
                logged = log_sample_to_eeprom(&record_count, TRIG_BUTTON, mirror_switches);
                delay_ms(40);
                while (rio_button_pressed() && !mcCheckchar()) {
                    delay_ms(10);
                }
                delay_ms(40);
                sec_accum = 0;
            } else {
                sec_accum++;
                if (sec_accum >= period_s) {
                    sec_accum = 0;
                    logged = log_sample_to_eeprom(&record_count, TRIG_TIMER, mirror_switches);
                }
            }

            if (!logged) {
                delay_ms(450); /* Hold off until 1Hz SQW low half-cycle finishes */
            }
            rio_irq2_rearm();
            last_irq = rio_irq2_count();
        }

        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == '+' || ch == '=') {
                period_s = (period_s < 3600) ? (uint16_t)(period_s + 5) : 3600;
                sec_accum = 0;
                eeprom_save_period(period_s);
                printf("Logging period set to %u seconds (saved to EEPROM).\r\n", period_s);
            } else if (ch == '-' || ch == '_') {
                period_s = (period_s > 5) ? (uint16_t)(period_s - 5) : 1;
                sec_accum = 0;
                eeprom_save_period(period_s);
                printf("Logging period set to %u seconds (saved to EEPROM).\r\n", period_s);
            } else if (ch == 'p' || ch == 'P') {
                preset_idx = (uint8_t)((preset_idx + 1) % NUM_PRESETS);
                period_s = *(presets + preset_idx);
                sec_accum = 0;
                eeprom_save_period(period_s);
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
                eeprom_save_count(0);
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
    RED_LED_ON();
    printf("\r\nLogger stopped cleanly & SQW parked high.\r\n");
}
