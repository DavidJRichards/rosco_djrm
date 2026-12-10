
#include "rosco_log.h"
#include "rosco_rtc_ee.h"

static bool rlog_write_bytes(uint16_t addr, const uint8_t *buf, uint16_t len) {
    for (uint16_t i = 0; i < len; i++) {
        if (!ee24_write_byte((uint16_t)(addr + i), buf[i])) {
            return false;
        }
    }
    return true;
}

void rlog_load_config(uint16_t *count, uint16_t *period_s) {
    uint8_t hdr[6];
    if (!ee24_read_bytes(RLOG_HDR_ADDR, hdr, 6)) {
        *count = 0;
        if (period_s) *period_s = RLOG_DEFAULT_PERIOD;
        return;
    }

    if (hdr[0] != RLOG_MAGIC_0 || hdr[1] != RLOG_MAGIC_1) {
        uint8_t init_hdr[6] = {
            RLOG_MAGIC_0, RLOG_MAGIC_1,
            0x00, 0x00,
            (uint8_t)(RLOG_DEFAULT_PERIOD >> 8),
            (uint8_t)(RLOG_DEFAULT_PERIOD & 0xFF)
        };
        (void)rlog_write_bytes(RLOG_HDR_ADDR, init_hdr, 6);
        *count = 0;
        if (period_s) *period_s = RLOG_DEFAULT_PERIOD;
        return;
    }

    *count = (uint16_t)(((uint16_t)hdr[2] << 8) | hdr[3]);
    if (period_s) {
        uint16_t p = (uint16_t)(((uint16_t)hdr[4] << 8) | hdr[5]);
        *period_s = (p >= 1 && p <= 3600) ? p : RLOG_DEFAULT_PERIOD;
    }
}

bool rlog_save_count(uint16_t count) {
    uint8_t cnt[2] = { (uint8_t)(count >> 8), (uint8_t)(count & 0xFF) };
    return rlog_write_bytes(0x0002, cnt, 2);
}

bool rlog_save_period(uint16_t period_s) {
    uint8_t per[2] = { (uint8_t)(period_s >> 8), (uint8_t)(period_s & 0xFF) };
    return rlog_write_bytes(0x0004, per, 2);
}

bool rlog_append(uint16_t *count, const rlog_record_t *rec) {
    uint16_t slot = (uint16_t)(*count % RLOG_MAX_RECS);
    uint16_t addr = (uint16_t)(RLOG_DATA_BASE + (slot * RLOG_REC_SIZE));

    uint8_t raw[RLOG_REC_SIZE];
    raw[0] = rec->year;
    raw[1] = rec->month;
    raw[2] = rec->day;
    raw[3] = rec->hours;
    raw[4] = rec->minutes;
    raw[5] = rec->seconds;
    raw[6] = (uint8_t)((uint16_t)rec->temp_tenths >> 8);
    raw[7] = (uint8_t)((uint16_t)rec->temp_tenths & 0xFF);
    raw[8] = rec->switches;
    raw[9] = rec->trigger;

    if (!rlog_write_bytes(addr, raw, RLOG_REC_SIZE)) {
        return false;
    }

    (*count)++;
    return rlog_save_count(*count);
}

bool rlog_read_record(uint16_t idx, rlog_record_t *rec_out) {
    if (idx >= RLOG_MAX_RECS) return false;

    uint8_t raw[RLOG_REC_SIZE];
    uint16_t addr = (uint16_t)(RLOG_DATA_BASE + (idx * RLOG_REC_SIZE));
    if (!ee24_read_bytes(addr, raw, RLOG_REC_SIZE)) {
        return false;
    }
    if (raw[0] == 0xFF) return false;

    rec_out->year        = raw[0];
    rec_out->month       = raw[1];
    rec_out->day         = raw[2];
    rec_out->hours       = raw[3];
    rec_out->minutes     = raw[4];
    rec_out->seconds     = raw[5];
    rec_out->temp_tenths = (int16_t)(((uint16_t)raw[6] << 8) | raw[7]);
    rec_out->switches    = raw[8];
    rec_out->trigger     = raw[9];
    return true;
}

const char *rlog_trigger_name(uint8_t trig) {
    switch (trig) {
        case RLOG_TRIG_BOOT:   return "BOOT";
        case RLOG_TRIG_TIMER:  return "TIMER";
        case RLOG_TRIG_BUTTON: return "BUTTON";
        case RLOG_TRIG_SWITCH: return "SWITCH";
        case RLOG_TRIG_MANUAL: return "MANUAL";
        default:               return "UNKNOWN";
    }
}
