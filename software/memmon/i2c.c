#include <stdbool.h>
#include <stdint.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "i2c.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "rosco_delay.h"

#define ROM_LEN 8
#define I2C_BUF_LEN 32

static void print_dec2(uint8_t v) {
    print_char('0' + (char)(v / 10));
    print_char('0' + (char)(v % 10));
}

void cmd_pldtest(void) {
    if (!check_exp_board()) return;
    ri2c_init();
    e68Println("ATF22V10C I/O lines initialized & parked idle HIGH (0x07).");
}

void cmd_i2cscan(void) {
    if (!check_exp_board()) return;
    ri2c_init();
    e68Println("Scanning I2C bus (0x08..0x77)...");
    uint8_t found = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        if (ri2c_probe(addr)) {
            e68Print("  ACK at 0x");
            print_hex8(addr);
            e68Println("");
            found++;
        }
    }
    if (found == 0) e68Println("No I2C devices found.");
}

void cmd_i2cr(char *args) {
    if (!check_exp_board()) return;
    uint32_t addr, reg, count = 1;
    if (!parse_hex(&args, &addr) || !parse_hex(&args, &reg)) {
        e68Println("Usage: i2cr <addr7> <reg> [count]");
        return;
    }
    parse_hex(&args, &count);
    if (count == 0 || count > I2C_BUF_LEN) count = 1;

    uint8_t buf[I2C_BUF_LEN];
    if (!ri2c_read_regs((uint8_t)addr, (uint8_t)reg, buf, (uint16_t)count)) {
        e68Println("I2C read NACK.");
        return;
    }
    for (uint16_t i = 0; i < (uint16_t)count; i++) {
        print_hex8(*(buf + i));
        print_char(' ');
    }
    e68Println("");
}

void cmd_i2cw(char *args) {
    if (!check_exp_board()) return;
    uint32_t addr, reg, val;
    if (!parse_hex(&args, &addr) || !parse_hex(&args, &reg) || !parse_hex(&args, &val)) {
        e68Println("Usage: i2cw <addr7> <reg> <val>");
        return;
    }
    if (ri2c_write_reg((uint8_t)addr, (uint8_t)reg, (uint8_t)val)) {
        e68Println("OK.");
    } else {
        e68Println("I2C write NACK.");
    }
}

void cmd_rtc(char *args) {
    if (!check_exp_board()) return;
    uint32_t yy, mm, dd, hh, mi, ss;
    if (parse_hex(&args, &yy) && parse_hex(&args, &mm) && parse_hex(&args, &dd) && parse_hex(&args, &hh) &&
        parse_hex(&args, &mi) && parse_hex(&args, &ss)) {
        ds1307_time_t t;
        t.year = (uint8_t)(((yy >> 4) * 10) + (yy & 0x0F));
        t.month = (uint8_t)(((mm >> 4) * 10) + (mm & 0x0F));
        t.day = (uint8_t)(((dd >> 4) * 10) + (dd & 0x0F));
        t.hours = (uint8_t)(((hh >> 4) * 10) + (hh & 0x0F));
        t.minutes = (uint8_t)(((mi >> 4) * 10) + (mi & 0x0F));
        t.seconds = (uint8_t)(((ss >> 4) * 10) + (ss & 0x0F));
        if (!ds1307_set_time(&t)) {
            e68Println("RTC write failed.");
            return;
        }
    }

    ds1307_time_t now;
    if (!ds1307_get_time(&now)) {
        e68Println("RTC read failed.");
        return;
    }
    e68Print("20");
    print_dec2(now.year);
    print_char('-');
    print_dec2(now.month);
    print_char('-');
    print_dec2(now.day);
    print_char(' ');
    print_dec2(now.hours);
    print_char(':');
    print_dec2(now.minutes);
    print_char(':');
    print_dec2(now.seconds);
    e68Println("");
}

void cmd_ee24(char *args) {
    if (!check_exp_board()) return;
    uint32_t addr16, val;
    if (!parse_hex(&args, &addr16)) {
        e68Println("Usage: ee24 <addr16> [val]");
        return;
    }
    if (parse_hex(&args, &val)) {
        if (!ee24_write_byte((uint16_t)addr16, (uint8_t)val)) {
            e68Println("EEPROM write failed.");
            return;
        }
        e68Println("OK.");
    } else {
        uint8_t b = 0;
        if (!ee24_read_bytes((uint16_t)addr16, &b, 1)) {
            e68Println("EEPROM read failed.");
            return;
        }
        e68Print("0x");
        print_hex8(b);
        e68Println("");
    }
}

void cmd_temp(void) {
    if (!check_exp_board()) return;
    int16_t tenths = 0;
    rdelay_calibrate();
    ri2c_init();
    if (!ds18b20_read_temp_tenths(&tenths)) {
        e68Println("DS18B20 read failed.");
        return;
    }
    if (tenths < 0) {
        print_char('-');
        tenths = (int16_t)-tenths;
    }
    uint8_t whole = (uint8_t)(tenths / 10);
    uint8_t frac = (uint8_t)(tenths % 10);
    if (whole >= 100) print_char('0' + (char)(whole / 100));
    print_dec2((uint8_t)(whole % 100));
    print_char('.');
    print_char('0' + (char)frac);
    e68Println(" C");
}

#if 0
void cmd_owid(void) {
    if (!check_exp_board()) return;
    rdelay_calibrate();
    uint8_t rom[ROM_LEN] = {0};
    bool ok = ds18b20_read_rom(rom);
    e68Print("scale="); print_hex8((uint8_t)rdelay_scale_x16); e68Print(" ROM: ");
    for (uint8_t i = 0; i < ROM_LEN; i++) {
        print_hex8(rom[i]);
        print_char(' ');
    }
    e68Println(ok ? "[CRC OK]" : "[CRC/PRESENCE FAIL]");
}
#else
void cmd_owid(void) {
    if (!check_exp_board()) return;
    rdelay_calibrate();
    uint8_t rom[ROM_LEN];
    if (!ds18b20_read_rom(rom)) {
        e68Println("DS18B20 ROM read failed.");
        return;
    }
    for (uint8_t i = 0; i < ROM_LEN; i++) {
        print_hex8(*(rom + i));
        print_char(' ');
    }
    e68Println("[CRC OK]");
}
#endif