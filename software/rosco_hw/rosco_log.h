#ifndef ROSCO_LOG_H
#define ROSCO_LOG_H

#include <stdbool.h>
#include <stdint.h>

#define RLOG_MAGIC_0        0x52  /* 'R' */
#define RLOG_MAGIC_1        0x33  /* '3' (8-byte packed format) */
#define RLOG_HDR_ADDR       0x0000
#define RLOG_DATA_BASE      0x0008
#define RLOG_REC_SIZE       8
#define RLOG_MAX_RECS       511
#define RLOG_DEFAULT_PERIOD 10

#define RLOG_TRIG_BOOT      0
#define RLOG_TRIG_TIMER     1
#define RLOG_TRIG_BUTTON    2
#define RLOG_TRIG_SWITCH    3
#define RLOG_TRIG_MANUAL    4

typedef struct {
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
    int16_t temp_tenths;
    uint8_t switches;
    uint8_t trigger;
} rlog_record_t;

void rlog_load_config(uint16_t *count, uint16_t *period_s);
bool rlog_save_count(uint16_t count);
bool rlog_save_period(uint16_t period_s);
bool rlog_append(uint16_t *count, const rlog_record_t *rec);
bool rlog_read_record(uint16_t idx, rlog_record_t *rec_out);
const char *rlog_trigger_name(uint8_t trig);

#endif
