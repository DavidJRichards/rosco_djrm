#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "xclock_gfx.h"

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

static void draw_clock_frame(const ds1307_time_t *t, bool rtc_ok, bool irq_sync) {
    const int cx = 108;
    const int cy = 120;
    const int r  = 94;

    gfx_clear(COL_NAVY);

    /* Outer bezel & dial face */
    gfx_fill_circle(cx, cy, r + 4, COL_SILVER);
    gfx_fill_circle(cx, cy, r, COL_BLACK);
    gfx_circle(cx, cy, r, COL_CYAN);
    gfx_circle(cx, cy, r - 2, COL_TEAL);

    /* 60 minute ticks and 12 bold hour markers */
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

    /* Cardinal hour numerals */
    gfx_draw_str_5x7(cx - 5,      cy - r + 16, "12", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx + r - 20, cy - 3,      "3",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - 2,      cy + r - 22, "6",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - r + 15, cy - 3,      "9",  COL_YELLOW, 0xFF, 1);

    /* Compute hand angles (0..59) */
    int sec_idx  = t->seconds % 60;
    int min_idx  = t->minutes % 60;
    int hour_idx = ((t->hours % 12) * 5 + (t->minutes / 12)) % 60;

    /* Hour hand (length 50, thick white) */
    int hx = cx + (50 * sin60[hour_idx]) / 256;
    int hy = cy - (50 * cos60_val(hour_idx)) / 256;
    gfx_thick_line(cx, cy, hx, hy, COL_WHITE);

    /* Minute hand (length 74, thick cyan) */
    int mx = cx + (74 * sin60[min_idx]) / 256;
    int my = cy - (74 * cos60_val(min_idx)) / 256;
    gfx_thick_line(cx, cy, mx, my, COL_CYAN);

    /* Second hand with counterweight tail (length 82, red) */
    int sx  = cx + (82 * sin60[sec_idx]) / 256;
    int sy  = cy - (82 * cos60_val(sec_idx)) / 256;
    int stx = cx - (16 * sin60[sec_idx]) / 256;
    int sty = cy + (16 * cos60_val(sec_idx)) / 256;
    gfx_line(stx, sty, sx, sy, COL_RED);

    /* Center hub cap */
    gfx_fill_circle(cx, cy, 4, COL_YELLOW);
    gfx_fill_circle(cx, cy, 2, COL_RED);

    /* Right-hand digital panel */
    const int px = 212;
    gfx_fill_rect(px, 24, 100, 192, COL_BLACK);
    gfx_draw_rect(px, 24, 100, 192, COL_CYAN);

    gfx_draw_str_5x7(px + 14, 34, "ROSCO M68K", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(px + 14, 46, "DS1307 RTC", COL_SILVER, 0xFF, 1);

    /* Digital HH:MM:SS (2x scale) */
    char time_buf[12];
    snprintf(time_buf, sizeof(time_buf), "%02u:%02u:%02u",
             (unsigned)t->hours, (unsigned)t->minutes, (unsigned)t->seconds);
    gfx_draw_str_5x7(px + 4, 76, time_buf, COL_GREEN, 0xFF, 2);

    /* Digital Date 20YY-MM-DD */
    char date_buf[16];
    snprintf(date_buf, sizeof(date_buf), "20%02u-%02u-%02u",
             (unsigned)t->year, (unsigned)t->month, (unsigned)t->day);
    gfx_draw_str_5x7(px + 20, 106, date_buf, COL_WHITE, 0xFF, 1);

    /* Status indicators */
    gfx_draw_str_5x7(px + 10, 138,
                     rtc_ok ? "RTC : ONLINE" : "RTC : FALLBACK",
                     rtc_ok ? COL_GREEN : COL_RED, 0xFF, 1);
    gfx_draw_str_5x7(px + 10, 152,
                     irq_sync ? "SYNC: 1HZ IRQ2" : "SYNC: 100HZ",
                     irq_sync ? COL_CYAN : COL_YELLOW, 0xFF, 1);

    gfx_draw_str_5x7(px + 16, 194, "PRESS Q QUIT", COL_SILVER, 0xFF, 1);
}

static void draw_static_dial(void) {
    const int cx = 108;
    const int cy = 120;
    const int r  = 94;

    gfx_clear(COL_NAVY);

    /* Outer bezel & dial face */
    gfx_fill_circle(cx, cy, r + 4, COL_SILVER);
    gfx_fill_circle(cx, cy, r, COL_BLACK);
    gfx_circle(cx, cy, r, COL_CYAN);
    gfx_circle(cx, cy, r - 2, COL_TEAL);

    /* 60 minute ticks and 12 bold hour markers */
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

    /* Cardinal hour numerals */
    gfx_draw_str_5x7(cx - 5,      cy - r + 16, "12", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx + r - 20, cy - 3,      "3",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - 2,      cy + r - 22, "6",  COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(cx - r + 15, cy - 3,      "9",  COL_YELLOW, 0xFF, 1);

    /* Right-hand digital panel frame & static labels */
    const int px = 212;
    gfx_fill_rect(px, 24, 100, 192, COL_BLACK);
    gfx_draw_rect(px, 24, 100, 192, COL_CYAN);

    gfx_draw_str_5x7(px + 14, 34, "ROSCO M68K", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(px + 14, 46, "DS1307 RTC", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(px + 16, 194, "PRESS Q QUIT", COL_SILVER, 0xFF, 1);
}

static void draw_dynamic_hands(const ds1307_time_t *t, bool rtc_ok, bool irq_sync) {
    const int cx = 108;
    const int cy = 120;
    const int px = 212;

    /* Restore inner dial area and digital readout + status lines (y = 72..166) */
    gfx_restore_rect(cx - 82, cy - 82, 164, 164);
    gfx_restore_rect(px + 2, 72, 96, 94);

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
    gfx_draw_str_5x7(px + 20, 106, date_buf, COL_WHITE, 0xFF, 1);

    gfx_draw_str_5x7(px + 10, 138,
                     rtc_ok ? "RTC : ONLINE" : "RTC : FALLBACK",
                     rtc_ok ? COL_GREEN : COL_RED, 0xFF, 1);

    gfx_draw_str_5x7(px + 10, 152,
                     irq_sync ? "SYNC: 1HZ IRQ2" : "SYNC: 100HZ",
                     irq_sync ? COL_CYAN : COL_YELLOW, 0xFF, 1);
}

/* 7-segment bitmask: bit0=top(a), bit1=top-right(b), bit2=bot-right(c),
   bit3=bottom(d), bit4=bot-left(e), bit5=top-left(f), bit6=middle(g) */
static const uint8_t seg7_map[10] = {
    0x3F, /* 0: a,b,c,d,e,f */
    0x06, /* 1: b,c */
    0x5B, /* 2: a,b,d,e,g */
    0x4F, /* 3: a,b,c,d,g */
    0x66, /* 4: b,c,f,g */
    0x6D, /* 5: a,c,d,f,g */
    0x7D, /* 6: a,c,d,e,f,g */
    0x07, /* 7: a,b,c */
    0x7F, /* 8: all 7 */
    0x6F  /* 9: a,b,c,d,f,g */
};

static void draw_7seg_digit(int x, int y, int w, int h, int thick, int digit, uint8_t on_col, uint8_t off_col) {
    uint8_t mask = (digit >= 0 && digit <= 9) ? seg7_map[digit] : 0;
    int half = h / 2;

    /* Horizontal segments: a (top), g (middle), d (bottom) */
    gfx_fill_rect(x + thick, y,                w - 2 * thick, thick, (mask & 0x01) ? on_col : off_col);
    gfx_fill_rect(x + thick, y + half - thick / 2, w - 2 * thick, thick, (mask & 0x40) ? on_col : off_col);
    gfx_fill_rect(x + thick, y + h - thick,    w - 2 * thick, thick, (mask & 0x08) ? on_col : off_col);

    /* Vertical segments: f (top-left), b (top-right), e (bot-left), c (bot-right) */
    int vlen = half - thick - 1;
    gfx_fill_rect(x,             y + thick,        thick, vlen, (mask & 0x20) ? on_col : off_col);
    gfx_fill_rect(x + w - thick, y + thick,        thick, vlen, (mask & 0x02) ? on_col : off_col);
    gfx_fill_rect(x,             y + half + 1,     thick, vlen, (mask & 0x10) ? on_col : off_col);
    gfx_fill_rect(x + w - thick, y + half + 1,     thick, vlen, (mask & 0x04) ? on_col : off_col);
}

static void draw_big_digital_static(void) {
    gfx_clear(COL_NAVY);
    gfx_fill_rect(12, 16, 296, 208, COL_BLACK);
    gfx_draw_rect(12, 16, 296, 208, COL_CYAN);
    gfx_draw_rect(14, 18, 292, 204, COL_TEAL);

    gfx_draw_str_5x7(28, 28, "ROSCO M68K CLASSIC V2", COL_YELLOW, 0xFF, 1);
    gfx_draw_str_5x7(220, 28, "DS1307 RTC", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(46, 206, "KEYS: [D] MODE   [Q] QUIT", COL_SILVER, 0xFF, 1);
}

static void draw_big_digital_dynamic(const ds1307_time_t *t, bool rtc_ok, bool irq_sync) {
    /* Restore inner display area (x=20..300, y=54..194) */
    gfx_restore_rect(20, 54, 280, 140);

    /* Hours (2 large 40x70 digits) */
    draw_7seg_digit(26,  62, 40, 70, 6, t->hours / 10, COL_GREEN, COL_DKGREEN);
    draw_7seg_digit(72,  62, 40, 70, 6, t->hours % 10, COL_GREEN, COL_DKGREEN);

    /* Pulsing colon */
    uint8_t colon_col = (t->seconds & 1U) ? COL_CYAN : COL_TEAL;
    gfx_fill_rect(119, 80, 6, 6, colon_col);
    gfx_fill_rect(119, 108, 6, 6, colon_col);

    /* Minutes (2 large 40x70 digits) */
    draw_7seg_digit(132, 62, 40, 70, 6, t->minutes / 10, COL_GREEN, COL_DKGREEN);
    draw_7seg_digit(178, 62, 40, 70, 6, t->minutes % 10, COL_GREEN, COL_DKGREEN);

    /* Seconds (2 medium 24x44 digits) */
    draw_7seg_digit(232, 88, 24, 44, 4, t->seconds / 10, COL_YELLOW, COL_OLIVE);
    draw_7seg_digit(262, 88, 24, 44, 4, t->seconds % 10, COL_YELLOW, COL_OLIVE);

    /* Date & live status footer */
    char date_buf[20];
    snprintf(date_buf, sizeof(date_buf), "DATE: 20%02u-%02u-%02u",
             (unsigned)t->year, (unsigned)t->month, (unsigned)t->day);
    gfx_draw_str_5x7(28, 154, date_buf, COL_WHITE, 0xFF, 1);

    gfx_draw_str_5x7(28, 174,
                     rtc_ok ? "RTC : ONLINE" : "RTC : FALLBACK",
                     rtc_ok ? COL_GREEN : COL_RED, 0xFF, 1);
    gfx_draw_str_5x7(164, 174,
                     irq_sync ? "SYNC: 1HZ IRQ2" : "SYNC: 100HZ",
                     irq_sync ? COL_CYAN : COL_YELLOW, 0xFF, 1);
}

void kmain(void) {
    rdelay_calibrate();
    ri2c_init();

    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);

    ds1307_time_t now = { 26, 12, 15, 19, 52, 0 };
    bool rtc_ok       = ds1307_get_time(&now);
    bool irq_live     = tsr_rtc_active();
    bool digital_mode = false; /* Start in Analog+Digital; press [D] or Space for Big Digital */

    draw_static_dial();
    gfx_save_background();
    draw_dynamic_hands(&now, rtc_ok, irq_live);
    gfx_present();

    uint32_t last_irq = *RTC_IRQ_CNT_PTR;
    uint32_t last_100 = *SYS_TICK_100HZ;

    while (true) {
        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q' || ch == 27) {
                break;
            } else if (ch == 'd' || ch == 'D' || ch == ' ') {
                digital_mode = !digital_mode;
                if (digital_mode) {
                    draw_big_digital_static();
                    gfx_save_background();
                    draw_big_digital_dynamic(&now, rtc_ok, irq_live);
                } else {
                    draw_static_dial();
                    gfx_save_background();
                    draw_dynamic_hands(&now, rtc_ok, irq_live);
                }
                gfx_present();
            }
        }

        uint32_t cur_irq = *RTC_IRQ_CNT_PTR;
        uint32_t cur_100 = *SYS_TICK_100HZ;
        bool tick_due = false;

        if (cur_irq != last_irq) {
            /* Hardware 1Hz RTC IRQ2 arrived */
            last_irq = cur_irq;
            last_100 = cur_100;
            irq_live = true;
            tick_due = true;
        } else if ((uint32_t)(cur_100 - last_100) >= (irq_live ? 125UL : 100UL)) {
            /* 1.25s timeout without IRQ2 -> jumper removed, fall back to 100Hz tick */
            last_100 = cur_100;
            irq_live = false;
            tick_due = true;
        }

        if (tick_due) {
            rtc_ok = ds1307_get_time(&now);
            if (!rtc_ok) {
                if (++now.seconds >= 60) {
                    now.seconds = 0;
                    if (++now.minutes >= 60) {
                        now.minutes = 0;
                        now.hours = (uint8_t)((now.hours + 1) % 24);
                    }
                }
            }

            if (digital_mode) {
                draw_big_digital_dynamic(&now, rtc_ok, irq_live);
                gfx_present_rect(20, 54, 280, 140);
            } else {
                draw_dynamic_hands(&now, rtc_ok, irq_live);
                gfx_present_rect(26, 38, 164, 164);
                gfx_present_rect(214, 72, 96, 94);
            }
        }
    }

    gfx_restore_console(saved_w, saved_tc);
}
