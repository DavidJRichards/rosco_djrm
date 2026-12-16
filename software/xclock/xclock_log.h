#ifndef XCLOCK_LOG_H
#define XCLOCK_LOG_H

#include <stdbool.h>
#include <stdint.h>
#include "rosco_rtc_ee.h"
#include "rosco_log.h"

#define XLOG_HIST_MAX RLOG_MAX_RECS

void xlog_init(bool *ee_logging_out, uint16_t *ee_count_out, uint16_t *period_out);
void xlog_record_sample(const ds1307_time_t *t, int16_t temp_tenths, uint8_t trig,
                        bool ee_logging, uint16_t *ee_count);
uint16_t xlog_hist_count(void);
void xlog_draw_sparkline(int x, int y, int w, int h);
void xlog_draw_full_screen(bool ee_logging, uint16_t ee_count, uint16_t period_s, int scroll_offset);

#endif
