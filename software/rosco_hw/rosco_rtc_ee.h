#ifndef ROSCO_RTC_EE_H
#define ROSCO_RTC_EE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t year;    /* 00-99 (2000-2099) */
    uint8_t month;   /* 1-12 */
    uint8_t day;     /* 1-31 */
    uint8_t hours;   /* 0-23 */
    uint8_t minutes; /* 0-59 */
    uint8_t seconds; /* 0-59 */
} ds1307_time_t;

/* DS1307 RTC (0x68) */
bool ds1307_get_time(ds1307_time_t *t);
bool ds1307_set_time(const ds1307_time_t *t);
bool ds1307_set_sqw(bool enable_1hz);

/* 24C32 4KB EEPROM (0x50) */
bool ee24_write_byte(uint16_t addr, uint8_t val);
bool ee24_read_bytes(uint16_t addr, uint8_t *buf, uint16_t len);

#endif
