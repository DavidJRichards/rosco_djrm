#include <stdio.h>
#include "xclock_gfx.h"
#include "xclock_log.h"
#include "rosco_parallel.h"

static rlog_record_t hist[XLOG_HIST_MAX];
static uint16_t hist_len = 0;

static void hist_push(const rlog_record_t *rec) {
    if (hist_len < XLOG_HIST_MAX) {
        hist[hist_len++] = *rec;
    } else {
        for (uint16_t i = 0; i < XLOG_HIST_MAX - 1; i++) {
            hist[i] = hist[i + 1];
        }
        hist[XLOG_HIST_MAX - 1] = *rec;
    }
}

void xlog_init(bool *ee_logging_out, uint16_t *ee_count_out, uint16_t *period_out) {
    hist_len = 0;
    uint16_t cnt = 0;
    uint16_t per = RLOG_DEFAULT_PERIOD;

    rpar_init();
    rlog_load_config(&cnt, &per);
    if (cnt > RLOG_MAX_RECS) cnt = RLOG_MAX_RECS;

    /* Load all stored records from 24C32 EEPROM into fast RAM history */
    rlog_record_t rec;
    for (uint16_t i = 0; i < cnt; i++) {
        if (rlog_read_record(i, &rec)) {
            hist_push(&rec);
        }
    }

    if (ee_logging_out) *ee_logging_out = false;
    if (ee_count_out)   *ee_count_out   = cnt;
    if (period_out)     *period_out     = per;
}

void xlog_record_sample(const ds1307_time_t *t, int16_t temp_tenths, uint8_t trig,
                        bool ee_logging, uint16_t *ee_count) {
    rlog_record_t rec = {
        t->year, t->month, t->day,
        t->hours, t->minutes, t->seconds,
        temp_tenths, rpar_read_a(), trig
    };
    hist_push(&rec);

    if (ee_logging && ee_count && *ee_count < RLOG_MAX_RECS) {
        (void)rlog_append(ee_count, &rec);
    }
}

uint16_t xlog_hist_count(void) {
    return hist_len;
}

static void calc_min_max(uint16_t start_idx, uint16_t n, int16_t *min_t, int16_t *max_t) {
    int16_t lo = hist[start_idx].temp_tenths;
    int16_t hi = lo;
    for (uint16_t i = 1; i < n; i++) {
        int16_t v = hist[start_idx + i].temp_tenths;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }

    /* Floor lo and ceil hi to exact whole-degree multiples (10 tenths = 1.0 C) */
    int16_t lo_deg = (lo >= 0) ? (int16_t)(lo / 10) : (int16_t)((lo - 9) / 10);
    int16_t hi_deg = (hi >= 0) ? (int16_t)((hi + 9) / 10) : (int16_t)(hi / 10);

    /* Ensure at least a 5.0 C (5 whole-degree intervals) span */
    while ((hi_deg - lo_deg) < 5) {
        lo_deg--;
        if ((hi_deg - lo_deg) < 5) {
            hi_deg++;
        }
    }

    *min_t = (int16_t)(lo_deg * 10);
    *max_t = (int16_t)(hi_deg * 10);
}

static void format_short_temp(char *buf, size_t len, int16_t t) {
    if (t < 0) {
        int16_t a = (int16_t)(-t);
        snprintf(buf, len, "-%d.%d", (int)(a / 10), (int)(a % 10));
    } else {
        snprintf(buf, len, "%d.%d", (int)(t / 10), (int)(t % 10));
    }
}

void xlog_draw_sparkline(int x, int y, int w, int h) {
    gfx_draw_rect(x, y, w, h, COL_TEAL);
    if (hist_len == 0) {
        gfx_draw_str_5x7(x + 8, y + (h / 2) - 3, "NO TEMP SAMPLES YET", COL_GRAY, 0xFF, 1);
        return;
    }

    int plot_x = x + 36;
    int plot_w = w - 40;
    int plot_y = y + 3;
    int plot_h = h - 6;

    uint16_t n = (hist_len > 96) ? 96 : hist_len;
    uint16_t start = (uint16_t)(hist_len - n);

    int16_t min_t = 0, max_t = 0;
    calc_min_max(start, n, &min_t, &max_t);

    char lbl[10];
    format_short_temp(lbl, sizeof(lbl), max_t);
    gfx_draw_str_5x7(x + 3, y + 3, lbl, COL_YELLOW, 0xFF, 1);
    format_short_temp(lbl, sizeof(lbl), min_t);
    gfx_draw_str_5x7(x + 3, y + h - 10, lbl, COL_CYAN, 0xFF, 1);

    int span = (int)(max_t - min_t);
    int prev_px = -1, prev_py = -1;
    for (uint16_t i = 0; i < n; i++) {
        int px = (n == 1) ? (plot_x + plot_w / 2)
                          : (plot_x + (int)((uint32_t)i * (uint32_t)(plot_w - 1) / (uint32_t)(n - 1)));
        int val = (int)(hist[start + i].temp_tenths - min_t);
        int py = plot_y + plot_h - 1 - (val * (plot_h - 1)) / span;

        if (prev_px >= 0) {
            gfx_line(prev_px, prev_py, px, py, COL_GREEN);
        }
        gfx_pset(px, py, COL_YELLOW);
        prev_px = px;
        prev_py = py;
    }
}

void xlog_draw_full_screen(bool ee_logging, uint16_t ee_count, uint16_t period_s, int scroll_offset) {
    gfx_clear(COL_NAVY);
    gfx_fill_rect(6, 6, 308, 228, COL_BLACK);
    gfx_draw_rect(6, 6, 308, 228, COL_CYAN);

    char hdr[48];
    snprintf(hdr, sizeof(hdr), "TEMP LOG (%u)  PER:%us  EE:%s(%u/%u)",
             (unsigned)hist_len, (unsigned)period_s,
             ee_logging ? "ON" : "OFF", (unsigned)ee_count, (unsigned)RLOG_MAX_RECS);
    gfx_draw_str_5x7(12, 12, hdr, COL_YELLOW, 0xFF, 1);

    /* Left Graph Box: x=12..192 (180w), y=28..188 (160h) */
    const int gx = 12, gy = 28, gw = 180, gh = 160;
    gfx_draw_rect(gx, gy, gw, gh, COL_TEAL);

    int list_top_idx = (int)hist_len - 1 - scroll_offset;
    if (list_top_idx < 0) list_top_idx = 0;
    int list_bot_idx = list_top_idx - 11;
    if (list_bot_idx < 0) list_bot_idx = 0;

    if (hist_len > 0) {
        int px0 = gx + 34, pw = gw - 38;
        int py0 = gy + 8,  ph = gh - 22;

        /* Keep 60-sample graph window anchored to newest until list scrolls past middle */
        int end_i = (int)hist_len - 1;
        if (list_bot_idx < end_i - 59) {
            end_i = list_bot_idx + 59;
            if (end_i >= (int)hist_len) end_i = (int)hist_len - 1;
        }
        uint16_t end_idx   = (uint16_t)end_i;
        uint16_t avail     = (uint16_t)(end_idx + 1);
        uint16_t n         = (avail > 60) ? 60 : avail;
        uint16_t start_idx = (uint16_t)(end_idx + 1 - n);

        int16_t min_t = 0, max_t = 0;
        calc_min_max(start_idx, n, &min_t, &max_t);
        int span = (int)(max_t - min_t);

        /* Integer Celsius horizontal grid lines */
        int deg_step = (span > 80) ? 20 : 10;
        for (int t_line = min_t; t_line <= max_t; t_line += deg_step) {
            int val = t_line - min_t;
            int gy_line = py0 + ph - 1 - (val * (ph - 1)) / span;
            gfx_line(px0, gy_line, px0 + pw - 1, gy_line, COL_GRAY);
        }

        char lbl[10];
        format_short_temp(lbl, sizeof(lbl), max_t);
        gfx_draw_str_5x7(gx + 3, py0, lbl, COL_YELLOW, 0xFF, 1);
        int mid_t = ((min_t + max_t) / 20) * 10;
        int mid_py = py0 + ph - 1 - ((mid_t - min_t) * (ph - 1)) / span;
        format_short_temp(lbl, sizeof(lbl), (int16_t)mid_t);
        gfx_draw_str_5x7(gx + 3, mid_py - 3, lbl, COL_WHITE, 0xFF, 1);
        format_short_temp(lbl, sizeof(lbl), min_t);
        gfx_draw_str_5x7(gx + 3, py0 + ph - 7, lbl, COL_CYAN, 0xFF, 1);

        int prev_x = -1, prev_y = -1;
        for (uint16_t i = 0; i < n; i++) {
            int rec_idx = (int)(start_idx + i);
            int px = (n == 1) ? (px0 + pw / 2)
                              : (px0 + (int)((uint32_t)i * (uint32_t)(pw - 1) / (uint32_t)(n - 1)));
            int val = (int)(hist[rec_idx].temp_tenths - min_t);
            int py = py0 + ph - 1 - (val * (ph - 1)) / span;

            bool in_list = (rec_idx >= list_bot_idx && rec_idx <= list_top_idx);
            bool is_live = (rec_idx == (int)hist_len - 1);

            if (prev_x >= 0) {
                gfx_thick_line(prev_x, prev_y, px, py, in_list ? COL_WHITE : COL_YELLOW);
            }
            if (is_live) {
                gfx_fill_circle(px, py, 2, COL_GREEN);
            } else if (in_list) {
                gfx_pset(px, py, COL_WHITE);
            }
            prev_x = px;
            prev_y = py;
        }

        /* X-axis start (left) and end (right) HH:MM timestamps */
        char t_start[8], t_end[8];
        snprintf(t_start, sizeof(t_start), "%02u:%02u",
                 (unsigned)hist[start_idx].hours, (unsigned)hist[start_idx].minutes);
        snprintf(t_end, sizeof(t_end), "%02u:%02u",
                 (unsigned)hist[end_idx].hours, (unsigned)hist[end_idx].minutes);
        gfx_draw_str_5x7(px0, gy + gh - 10, t_start, COL_SILVER, 0xFF, 1);
        gfx_draw_str_5x7(px0 + pw - 30, gy + gh - 10, t_end,
                         (end_idx == hist_len - 1) ? COL_GREEN : COL_SILVER, 0xFF, 1);
    } else {
        gfx_draw_str_5x7(gx + 30, gy + 76, "NO DATA YET", COL_GRAY, 0xFF, 1);
    }

    /* Right Log List Box: x=196..308 (112w), y=28..188 (160h) */
    const int lx = 196, ly = 28, lw = 112, lh = 160;
    gfx_draw_rect(lx, ly, lw, lh, COL_TEAL);

    char list_hdr[24];
    if (hist_len == 0) {
        snprintf(list_hdr, sizeof(list_hdr), "TIME     TEMP");
    } else {
        int top_num = scroll_offset + 1;
        int bot_num = scroll_offset + 12;
        if (bot_num > (int)hist_len) bot_num = (int)hist_len;
        snprintf(list_hdr, sizeof(list_hdr), "ROWS %d-%d/%u",
                 top_num, bot_num, (unsigned)hist_len);
    }
    gfx_draw_str_5x7(lx + 6, ly + 5, list_hdr, COL_CYAN, 0xFF, 1);
    gfx_line(lx + 2, ly + 15, lx + lw - 3, ly + 15, COL_TEAL);

    if (hist_len > 0) {
        for (int r = 0; r < 12; r++) {
            int idx = list_top_idx - r;
            if (idx < 0) break;
            const rlog_record_t *rec = &hist[idx];
            char tstr[10], row_buf[22];
            format_short_temp(tstr, sizeof(tstr), rec->temp_tenths);
            snprintf(row_buf, sizeof(row_buf), "%02u:%02u:%02u %sC",
                     (unsigned)rec->hours, (unsigned)rec->minutes, (unsigned)rec->seconds, tstr);
            uint8_t row_col = (idx == (int)hist_len - 1) ? COL_GREEN : COL_WHITE;
            gfx_draw_str_5x7(lx + 5, ly + 20 + r * 11, row_buf, row_col, 0xFF, 1);
        }
    }

    gfx_draw_str_5x7(12, 198, "[G/D] CLOCK  [T] SAMPLE  [L] EE LOG  [Q] QUIT", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(12, 212, "[+/-] PERIOD [P] PRESET  [C] CLEAR [U/N/I/M] SCRL", COL_SILVER, 0xFF, 1);
}
