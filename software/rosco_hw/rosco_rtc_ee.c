#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"

#define DS1307_ADDR 0x68
#define EE24_ADDR   0x50

static uint8_t bcd_to_bin(uint8_t bcd) {
    return (uint8_t)(((bcd >> 4) * 10) + (bcd & 0x0F));
}

static uint8_t bin_to_bcd(uint8_t bin) {
    return (uint8_t)(((bin / 10) << 4) | (bin % 10));
}

#define DS1307_REGS 7

#define DS1307_BUF_SIZE 7

bool ds1307_get_time(ds1307_time_t *t) {
    uint8_t buf[DS1307_BUF_SIZE];
    if (!ri2c_read_regs(DS1307_ADDR, 0x00, buf, DS1307_BUF_SIZE)) return false;

    t->seconds = bcd_to_bin(*(buf + 0) & 0x7F);
    t->minutes = bcd_to_bin(*(buf + 1) & 0x7F);
    t->hours   = bcd_to_bin(*(buf + 2) & 0x3F);
    t->day     = bcd_to_bin(*(buf + 4) & 0x3F);
    t->month   = bcd_to_bin(*(buf + 5) & 0x1F);
    t->year    = bcd_to_bin(*(buf + 6));
    return true;
}

bool ds1307_set_time(const ds1307_time_t *t) {
    ri2c_start();
    bool ok = ri2c_write_byte(DS1307_ADDR << 1) &&
              ri2c_write_byte(0x00) &&
              ri2c_write_byte(bin_to_bcd(t->seconds) & 0x7F) &&
              ri2c_write_byte(bin_to_bcd(t->minutes)) &&
              ri2c_write_byte(bin_to_bcd(t->hours) & 0x3F) &&
              ri2c_write_byte(0x01) &&
              ri2c_write_byte(bin_to_bcd(t->day)) &&
              ri2c_write_byte(bin_to_bcd(t->month)) &&
              ri2c_write_byte(bin_to_bcd(t->year));
    ri2c_stop();
    return ok;
}

bool ds1307_set_sqw(bool enable_1hz) {
    return ri2c_write_reg(DS1307_ADDR, 0x07, enable_1hz ? 0x10 : 0x80);
}

bool ee24_write_byte(uint16_t addr, uint8_t val) {
    ri2c_start();
    bool ok = ri2c_write_byte(EE24_ADDR << 1) &&
              ri2c_write_byte((uint8_t)(addr >> 8)) &&
              ri2c_write_byte((uint8_t)(addr & 0xFF)) &&
              ri2c_write_byte(val);
    ri2c_stop();
    if (!ok) return false;

    /* Acknowledge polling (~5 ms internal EEPROM write cycle) */
    for (int i = 0; i < 100; i++) {
        ri2c_start();
        bool ready = ri2c_write_byte(EE24_ADDR << 1);
        ri2c_stop();
        if (ready) return true;
    }
    return false;
}

bool ee24_read_bytes(uint16_t addr, uint8_t *buf, uint16_t len) {
    ri2c_start();
    if (!ri2c_write_byte(EE24_ADDR << 1) ||
        !ri2c_write_byte((uint8_t)(addr >> 8)) ||
        !ri2c_write_byte((uint8_t)(addr & 0xFF))) {
        ri2c_stop();
        return false;
    }
    ri2c_start();
    if (!ri2c_write_byte((EE24_ADDR << 1) | 1)) {
        ri2c_stop();
        return false;
    }
    for (uint16_t i = 0; i < len; i++) {
        *(buf + i) = ri2c_read_byte(i + 1 < len);
    }
    ri2c_stop();
    return true;
}
