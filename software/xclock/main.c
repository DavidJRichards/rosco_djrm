#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "xclock_gfx.h"
#include "xclock_log.h"

#define RTC_IRQ_CNT_PTR ((volatile uint32_t *)0x000003F4UL)
#define SYS_TICK_100HZ  ((volatile uint32_t *)0x0000040CUL)

/* sin(2*pi*i/60) * 256 for i = 0..59 (0 = 12 o'clock) */
static const int16_t sin60[60] = {
       0,   27,   53,   79,  104,  128,  150,  171,  190,  207,
     222,  234,  243,  250,  254,  256,  254,  250,  243,  234,
     222,  207,  190,  171,  150,  128,  104,   79,   53,   27,
       0,  -27,  -53,  -79, -104, -128, -150, -171, -190, -207,
    -222, -234, -243, -250, -254, -256, -254, -250, -243, -234,
    -222, -207, -190, -171, -150, -128, -104,  -79,  -53,  -27
};

static inline int16_t cos60_val(int idx) {
    return sin60[(idx + 15) % 60];
}

static bool tsr_rtc_active(void) {
    uint32_t c0 = *RTC_IRQ_CNT_PTR;
    uint32_t t0 = *SYS_TICK_100HZ;
    while ((uint32_t)(*SYS_TICK_100HZ - t0) < 115UL) {
        if (*RTC_IRQ_CNT_PTR != c0) return true;
    }
    return false;
}

static void format_temp_str(char *buf, size_t len, bool temp_ok, int16_t tenths) {
    if (!temp_ok) {
        snprintf(buf, len, "TEMP: --.- C");
        return;
    }
    if (tenths < 0) {
        int16_t abs_t = (int16_t)(-tenths);
        snprintf(buf, len, "TEMP:-%d.%d C", (int)(abs_t / 10), (int)(abs_t % 10));
    } else {
        snprintf(buf, len, "TEMP: %d.%d C", (int)(tenths / 10), (int)(tenths % 10));
    }
}

static void draw_static_dial(void) {
    const int cx = 108;
    const int cy = 120;
    const int r  = 94;

    gfx_clear(COL_NAVY);

    gfx_fill_circle(cx, cy, r + 4, COL_SILVER);
    gfx_fill_circle(cx, cy, r, COL_BLACK);
    gfx_circle(cx, cy, r, COL_CYAN);
    gfx_circle(cx, cy, r - 2, COL_TEAL);

    for (int i = 0; i < 60; i++) {
        int s = sin60[i];
        int c = cos60_val(i);
        int inner = (i % 5 == 0) ? (r - 12) : (r - 6);
        int outer = r - 3;

        int x0 = cx + (inner * s) / 256;
        int y0 = cy - (inner * c) / 256;
        int x1 = cx + (outer * s) / 256;
        int y1 = cy - (outer * c) / 256;

        if (i % 15 == 0) {
            gfx_thick_line(x0, y0, x1, y1, COL_YELLOW);
        } else if (i % 5 == 0) {
            gfx_thick_line(x0, y0, x1, y1, COL_WHITE);
        } else {
            gfx_line(x0, y0, x1, y1, COL_GRAY);
        }
    }

    gfx_draw_str_5x7(cx - 5,      cy - r + 16, "12", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx + r - 20, cy - 3,      "3",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - 2,      cy + r - 22, "6",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - r + 15, cy - 3,      "9",  COL_YELLOW, 0xFF, 1);

    const int px = 212;
    gfx_fill_rect(px, 24, 100, 192, COL_BLACK);
    gfx_draw_rect(px, 24, 100, 192, COL_CYAN);

    gfx_draw_str_5x7(px + 14, 34, "ROSCO M68K", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(px + 14, 46, "DS1307 RTC", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(px + 10, 194, "D:MODE  Q:QUIT", COL_SILVER, 0xFF, 1);
}

static void draw_dynamic_hands(const ds1307_time_t *t, bool rtc_ok, bool irq_sync,
                               bool temp_ok, int16_t temp_tenths) {
    const int cx = 108;
    const int cy = 120;
    const int px = 212;

    gfx_restore_rect(cx - 82, cy - 82, 164, 164);
    gfx_restore_rect(px + 2, 72, 96, 106);

    int sec_idx  = t->seconds % 60;
    int min_idx  = t->minutes % 60;
    int hour_idx = ((t->hours % 12) * 5 + (t->minutes / 12)) % 60;

    int hx = cx + (50 * sin60[hour_idx]) / 256;
    int hy = cy - (50 * cos60_val(hour_idx)) / 256;
    gfx_thick_line(cx, cy, hx, hy, COL_WHITE);

    int mx = cx + (72 * sin60[min_idx]) / 256;
    int my = cy - (72 * cos60_val(min_idx)) / 256;
    gfx_thick_line(cx, cy, mx, my, COL_CYAN);

    int sx  = cx + (78 * sin60[sec_idx]) / 256;
    int sy  = cy - (78 * cos60_val(sec_idx)) / 256;
    int stx = cx - (16 * sin60[sec_idx]) / 256;
    int sty = cy + (16 * cos60_val(sec_idx)) / 256;
    gfx_line(stx, sty, sx, sy, COL_RED);

    gfx_fill_circle(cx, cy, 4, COL_YELLOW);
    gfx_fill_circle(cx, cy, 2, COL_RED);

    char time_buf[12];
    snprintf(time_buf, sizeof(time_buf), "%02u:%02u:%02u",
             (unsigned)t->hours, (unsigned)t->minutes, (unsigned)t->seconds);
    gfx_draw_str_5x7(px + 4, 76, time_buf, COL_GREEN, 0xFF, 2);

    char date_buf[16];
    snprintf(date_buf, sizeof(date_buf), "20%02u-%02u-%02u",
             (unsigned)t->year, (unsigned)t->month, (unsigned)t->day);
    gfx_draw_str_5x7(px + 20, 104, date_buf, COL_WHITE, 0xFF, 1);

    char temp_buf[18];
    format_temp_str(temp_buf, sizeof(temp_buf), temp_ok, temp_tenths);
    gfx_draw_str_5x7(px + 10, 122, temp_buf, temp_ok ? COL_YELLOW : COL_GRAY, 0xFF, 1);

    gfx_draw_str_5x7(px + 10, 142,
                     rtc_ok ? "RTC : ONLINE" : "RTC : FALLBACK",
                     rtc_ok ? COL_GREEN : COL_RED, 0xFF, 1);

    gfx_draw_str_5x7(px + 10, 156,
                     irq_sync ? "SYNC: 1HZ IRQ2" : "SYNC: 100HZ",
                     irq_sync ? COL_CYAN : COL_YELLOW, 0xFF, 1);
}
//cut
static const uint8_t seg7_map[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

static void draw_7seg_digit(int x, int y, int w, int h, int thick, int digit, uint8_t on_col, uint8_t off_col) {
    uint8_t mask = (digit >= 0 && digit <= 9) ? seg7_map[digit] : 0;
    int half = h / 2;

    gfx_fill_rect(x + thick, y,                    w - 2 * thick, thick, (mask & 0x01) ? on_col : off_col);
    gfx_fill_rect(x + thick, y + half - thick / 2, w - 2 * thick, thick, (mask & 0x40) ? on_col : off_col);
    gfx_fill_rect(x + thick, y + h - thick,        w - 2 * thick, thick, (mask & 0x08) ? on_col : off_col);

    int vlen = half - thick - 1;
    gfx_fill_rect(x,             y + thick,    thick, vlen, (mask & 0x20) ? on_col : off_col);
    gfx_fill_rect(x + w - thick, y + thick,    thick, vlen, (mask & 0x02) ? on_col : off_col);
    gfx_fill_rect(x,             y + half + 1, thick, vlen, (mask & 0x10) ? on_col : off_col);
    gfx_fill_rect(x + w - thick, y + half + 1, thick, vlen, (mask & 0x04) ? on_col : off_col);
}

static void draw_big_digital_static(void) {
    gfx_clear(COL_NAVY);
    gfx_fill_rect(12, 16, 296, 208, COL_BLACK);
    gfx_draw_rect(12, 16, 296, 208, COL_CYAN);
    gfx_draw_rect(14, 18, 292, 204, COL_TEAL);

    gfx_draw_str_5x7(28, 28, "ROSCO M68K CLASSIC V2", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(220, 28, "DS1307 RTC", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(24, 206, "[D] MODE  [G] GRAPH  [T] TEMP  [Q] QUIT", COL_SILVER, 0xFF, 1);
}

static void draw_big_digital_dynamic(const ds1307_time_t *t, bool rtc_ok, bool irq_sync,
                                     bool temp_ok, int16_t temp_tenths) {
    gfx_restore_rect(20, 52, 280, 150);

    draw_7seg_digit(26,  56, 40, 70, 6, t->hours / 10, COL_GREEN, COL_DKGREEN);
    draw_7seg_digit(72,  56, 40, 70, 6, t->hours % 10, COL_GREEN, COL_DKGREEN);

    uint8_t colon_col = (t->seconds & 1U) ? COL_CYAN : COL_TEAL;
    gfx_fill_rect(119, 74, 6, 6, colon_col);
    gfx_fill_rect(119, 102, 6, 6, colon_col);

    draw_7seg_digit(132, 56, 40, 70, 6, t->minutes / 10, COL_GREEN, COL_DKGREEN);
    draw_7seg_digit(178, 56, 40, 70, 6, t->minutes % 10, COL_GREEN, COL_DKGREEN);

    draw_7seg_digit(232, 82, 24, 44, 4, t->seconds / 10, COL_YELLOW, COL_OLIVE);
    draw_7seg_digit(262, 82, 24, 44, 4, t->seconds % 10, COL_YELLOW, COL_OLIVE);

    char date_buf[22];
    snprintf(date_buf, sizeof(date_buf), "DATE: 20%02u-%02u-%02u",
             (unsigned)t->year, (unsigned)t->month, (unsigned)t->day);
    gfx_draw_str_5x7(28, 136, date_buf, COL_WHITE, 0xFF, 1);

    char temp_buf[18];
    format_temp_str(temp_buf, sizeof(temp_buf), temp_ok, temp_tenths);
    gfx_draw_str_5x7(164, 136, temp_buf, temp_ok ? COL_YELLOW : COL_GRAY, 0xFF, 1);

    gfx_draw_str_5x7(28, 150,
                     rtc_ok ? "RTC : ONLINE" : "RTC : FALLBACK",
                     rtc_ok ? COL_GREEN : COL_RED, 0xFF, 1);
    gfx_draw_str_5x7(164, 150,
                     irq_sync ? "SYNC: 1HZ IRQ2" : "SYNC: 100HZ",
                     irq_sync ? COL_CYAN : COL_YELLOW, 0xFF, 1);

    /* Compact rolling temperature sparkline at bottom */
    xlog_draw_sparkline(24, 164, 272, 34);
}

void kmain(void) {
    rdelay_calibrate();
    ri2c_init();

    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);

    bool ee_logging    = false;
    uint16_t ee_count  = 0;
    uint16_t log_per   = RLOG_DEFAULT_PERIOD;
    xlog_init(&ee_logging, &ee_count, &log_per);

    ds1307_time_t now  = { 26, 12, 16, 14, 30, 0 };
    bool rtc_ok        = ds1307_get_time(&now);
    int16_t temp_c10   = 0;
    bool temp_ok       = ds18b20_read_temp_tenths(&temp_c10);
    if (temp_ok) {
        xlog_record_sample(&now, temp_c10, RLOG_TRIG_BOOT, ee_logging, &ee_count);
    }

    bool irq_live      = tsr_rtc_active();
    uint8_t view_mode  = 0; /* 0 = Analog+Digital, 1 = Big Digital+Sparkline, 2 = Full Graph+List */
    int scroll_off     = 0;
    uint16_t sec_accum = 0;

    draw_static_dial();
    gfx_save_background();
    draw_dynamic_hands(&now, rtc_ok, irq_live, temp_ok, temp_c10);
    gfx_present();

    uint32_t last_irq        = *RTC_IRQ_CNT_PTR;
    uint32_t irq_at_last_sec = last_irq;
    uint8_t  last_sec        = now.seconds;
    uint8_t  missed_irq_secs = 0;
    static const uint16_t per_presets[] = { 2, 5, 10, 30, 60, 300 };
    uint8_t preset_idx = 2; /* Default 10s */

    while (true) {
            while (mcCheckchar()) {
                char ch = (char)mcReadchar();
                if (ch == 'q' || ch == 'Q' || ch == 27) {
                    gfx_restore_console(saved_w, saved_tc);
                    return;
                } else if (ch == 'd' || ch == 'D' || ch == ' ') {
                    view_mode = (view_mode == 1) ? 0 : 1;
                    if (view_mode == 1) {
                        draw_big_digital_static();
                        gfx_save_background();
                        draw_big_digital_dynamic(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                    } else {
                        draw_static_dial();
                        gfx_save_background();
                        draw_dynamic_hands(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                    }
                    gfx_present();
                } else if (ch == 'g' || ch == 'G') {
                    if (view_mode == 2) {
                        view_mode = 0;
                        draw_static_dial();
                        gfx_save_background();
                        draw_dynamic_hands(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                    } else {
                        view_mode = 2;
                        scroll_off = 0;
                        xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    }
                    gfx_present();
                } else if (ch == 't' || ch == 'T') {
                    temp_ok = ds18b20_read_temp_tenths(&temp_c10);
                    if (temp_ok) {
                        xlog_record_sample(&now, temp_c10, RLOG_TRIG_MANUAL, ee_logging, &ee_count);
                    }
                    if (view_mode == 2) {
                        xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                        gfx_present();
                    } else if (view_mode == 1) {
                        draw_big_digital_dynamic(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                        gfx_present_rect(20, 52, 280, 150);
                    } else {
                        draw_dynamic_hands(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                        gfx_present_rect(214, 72, 96, 106);
                    }
                } else if (ch == 'l' || ch == 'L') {
                    ee_logging = !ee_logging;
                    if (view_mode == 2) {
                        xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                        gfx_present();
                    }
            } else if ((ch == 'u' || ch == 'U') && view_mode == 2) {
                if (scroll_off > 0) {
                    scroll_off--;
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if ((ch == 'n' || ch == 'N') && view_mode == 2) {
                uint16_t max_off = (xlog_hist_count() > 12) ? (uint16_t)(xlog_hist_count() - 12) : 0;
                if (scroll_off < (int)max_off) {
                    scroll_off++;
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if ((ch == 'i' || ch == 'I') && view_mode == 2) {
                if (scroll_off > 0) {
                    scroll_off = (scroll_off > 12) ? (scroll_off - 12) : 0;
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if ((ch == 'm' || ch == 'M') && view_mode == 2) {
                uint16_t max_off = (xlog_hist_count() > 12) ? (uint16_t)(xlog_hist_count() - 12) : 0;
                if (scroll_off < (int)max_off) {
                    scroll_off += 12;
                    if (scroll_off > (int)max_off) scroll_off = (int)max_off;
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if (ch == '+' || ch == '=') {
                log_per = (log_per < 3600) ? (uint16_t)(log_per + 5) : 3600;
                sec_accum = 0;
                (void)rlog_save_period(log_per);
                if (view_mode == 2) {
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if (ch == '-' || ch == '_') {
                log_per = (log_per > 6) ? (uint16_t)(log_per - 5) : 2;
                sec_accum = 0;
                (void)rlog_save_period(log_per);
                if (view_mode == 2) {
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if (ch == 'p' || ch == 'P') {
                preset_idx = (uint8_t)((preset_idx + 1) % 6);
                log_per = per_presets[preset_idx];
                sec_accum = 0;
                (void)rlog_save_period(log_per);
                if (view_mode == 2) {
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            } else if ((ch == 'c' || ch == 'C') && view_mode == 2) {
                ee_count = 0;
                (void)rlog_save_count(0);
                xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                gfx_present();
            }
        }

        uint32_t cur_irq = *RTC_IRQ_CNT_PTR;
        if (cur_irq != last_irq) {
            last_irq = cur_irq;
            missed_irq_secs = 0;
            irq_live = true;
        }

        rdelay_ms(40);
        rtc_ok = ds1307_get_time(&now);

        if (rtc_ok && now.seconds != last_sec) {
            if (cur_irq == irq_at_last_sec) {
                if (++missed_irq_secs >= 2) {
                    irq_live = false;
                }
            }
            irq_at_last_sec = cur_irq;
            last_sec = now.seconds;

            if (view_mode == 1) {
                draw_big_digital_dynamic(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                gfx_present_rect(20, 52, 280, 150);
            } else if (view_mode == 0) {
                draw_dynamic_hands(&now, rtc_ok, irq_live, temp_ok, temp_c10);
                gfx_present_rect(26, 38, 164, 164);
                gfx_present_rect(214, 72, 96, 106);
            }

            if (++sec_accum >= log_per) {
                sec_accum = 0;
                temp_ok = ds18b20_read_temp_tenths(&temp_c10);
                if (temp_ok) {
                    xlog_record_sample(&now, temp_c10, RLOG_TRIG_TIMER, ee_logging, &ee_count);
                }
                if (view_mode == 2) {
                    xlog_draw_full_screen(ee_logging, ee_count, log_per, scroll_off);
                    gfx_present();
                }
            }
        }
    }

    gfx_restore_console(saved_w, saved_tc);
}
