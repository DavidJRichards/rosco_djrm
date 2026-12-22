#include "xtui.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include <easy68k/easy68k.h>

/* Mouse mirror exposed by kemojo_ikbd TSR in low RAM */
#define MOUSE_X_RAM   (*(volatile int16_t *)0x000003F8UL)
#define MOUSE_Y_RAM   (*(volatile int16_t *)0x000003FAUL)
#define MOUSE_BTN_RAM (*(volatile uint8_t *)0x000003FCUL)

typedef struct {
    char    ch;
    uint8_t attr;
} xtui_cell_t;

static xtui_cell_t cur_buf[XTUI_MAX_ROWS][XTUI_MAX_COLS];
static xtui_cell_t prev_buf[XTUI_MAX_ROWS][XTUI_MAX_COLS];

static uint8_t scr_cols = 80;
static uint8_t scr_rows = 30;
static uint8_t prev_mx  = 40;
static uint8_t prev_my  = 15;
static uint8_t prev_btn = 0;

static void out_str(const char *s) {
//        e68Print((char *)s);
        mcPrint((char *)s);
}

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

void xtui_init(void) {
    scr_cols = 80;
    scr_rows = 60;

    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR != 0) {
        xv_prep();
        uint16_t vw = xosera_vid_width();
        scr_cols = (vw >= 800) ? 106 : 80;
    }

    memset(prev_buf, 0xFF, sizeof(prev_buf));
    xtui_clear(XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK));
    /* Always select Xosera Font 2 (PC 8x8 CP437 box glyphs), disable wrap & hw cursor */
    out_str("\x1b*\x1b[0m\x1b[?7l\x1b[?25l\x1b[2J\x1b[H");
}

void xtui_shutdown(void) {
    /* Restore autowrap (\x1b[?7h) & blinking cursor (\x1b[?25h) */
    out_str("\x1b(\x1b[0m\x1b[?7h\x1b[?25h\x1b[2J\x1b[H");
}

uint8_t xtui_cols(void) { return scr_cols; }
uint8_t xtui_rows(void) { return scr_rows; }

void xtui_clear(uint8_t attr) {
    for (uint8_t r = 0; r < scr_rows; r++) {
        for (uint8_t c = 0; c < scr_cols; c++) {
            cur_buf[r][c].ch   = ' ';
            cur_buf[r][c].attr = attr;
        }
    }
}

void xtui_putc(int x, int y, char ch, uint8_t attr) {
    if (x < 0 || y < 0 || x >= (int)scr_cols || y >= (int)scr_rows) return;
    cur_buf[y][x].ch   = ch;
    cur_buf[y][x].attr = attr;
}

void xtui_puts(int x, int y, const char *s, uint8_t attr) {
    while (*s && x < (int)scr_cols) {
        xtui_putc(x++, y, *s++, attr);
    }
}

void xtui_puts_clipped(int x, int y, int max_w, const char *s, uint8_t attr) {
    int end_x = x + max_w;
    if (end_x > (int)scr_cols) end_x = (int)scr_cols;
    while (*s && x < end_x) {
        xtui_putc(x++, y, *s++, attr);
    }
    while (x < end_x) {
        xtui_putc(x++, y, ' ', attr);
    }
}

void xtui_fill_rect(int x, int y, int w, int h, char ch, uint8_t attr) {
    for (int r = y; r < y + h; r++) {
        for (int c = x; c < x + w; c++) {
            xtui_putc(c, r, ch, attr);
        }
    }
}

void xtui_draw_box(int x, int y, int w, int h, bool dbl, const char *title, uint8_t attr) {
    if (w < 2 || h < 2) return;

    /* IBM CP437 box-drawing glyphs (row 7 of Xosera ST/PC fonts) */
    char tl = (char)(dbl ? 0xC9 : 0xDA); /* ╔ or ┌ */
    char tr = (char)(dbl ? 0xBB : 0xBF); /* ╗ or ┐ */
    char bl = (char)(dbl ? 0xC8 : 0xC0); /* ╚ or └ */
    char br = (char)(dbl ? 0xBC : 0xD9); /* ╝ or ┘ */
    char hz = (char)(dbl ? 0xCD : 0xC4); /* ═ or ─ */
    char vt = (char)(dbl ? 0xBA : 0xB3); /* ║ or │ */

    xtui_putc(x, y, tl, attr);
    xtui_putc(x + w - 1, y, tr, attr);
    xtui_putc(x, y + h - 1, bl, attr);
    xtui_putc(x + w - 1, y + h - 1, br, attr);

    for (int c = x + 1; c < x + w - 1; c++) {
        xtui_putc(c, y, hz, attr);
        xtui_putc(c, y + h - 1, hz, attr);
    }
    for (int r = y + 1; r < y + h - 1; r++) {
        xtui_putc(x, r, vt, attr);
        xtui_putc(x + w - 1, r, vt, attr);
    }
    if (title && *title && w > 6) {
        xtui_putc(x + 2, y, ' ', attr);
        int tx = x + 3;
        int max_tx = x + w - 4;
        const char *tp = title;
        while (*tp && tx < max_tx) {
            xtui_putc(tx++, y, *tp++, attr);
        }
        xtui_putc(tx, y, ' ', attr);
    }
}

void xtui_draw_hline(int x, int y, int w, bool dbl, uint8_t attr) {
    char hz = (char)(dbl ? 0xCD : 0xC4);
    for (int c = x; c < x + w; c++) xtui_putc(c, y, hz, attr);
}

void xtui_list_draw(xtui_list_t *lst) {
    uint8_t b_attr = lst->focused ? lst->focus_attr : lst->border_attr;
    xtui_draw_box(lst->x, lst->y, lst->w, lst->h, lst->focused, lst->title, b_attr);

    int vis = (int)lst->h - 2;
    if (vis <= 0) return;

    if (lst->sel_index < 0) lst->sel_index = 0;
    if (lst->sel_index >= lst->item_count) lst->sel_index = lst->item_count - 1;
    if (lst->sel_index < 0) lst->sel_index = 0;

    if (lst->sel_index < lst->top_index) lst->top_index = lst->sel_index;
    if (lst->sel_index >= lst->top_index + vis) lst->top_index = lst->sel_index - vis + 1;
    if (lst->top_index < 0) lst->top_index = 0;

    static char row_txt[XTUI_MAX_COLS];
    for (int r = 0; r < vis; r++) {
        int idx = lst->top_index + r;
        int ry  = (int)lst->y + 1 + r;
        if (idx < lst->item_count && lst->get_row) {
            uint8_t attr = lst->item_attr;
            row_txt[0] = '\0';
            lst->get_row(idx, row_txt, (int)lst->w - 2, &attr, lst->user);
            if (idx == lst->sel_index && lst->focused) attr = lst->sel_attr;
            xtui_puts_clipped((int)lst->x + 1, ry, (int)lst->w - 2, row_txt, attr);
        } else {
            xtui_puts_clipped((int)lst->x + 1, ry, (int)lst->w - 2, "", lst->item_attr);
        }
    }

    /* Proportional scrollbar on right border */
    if (lst->item_count > vis && vis > 2) {
        int sb_x  = (int)lst->x + (int)lst->w - 1;
        int thumb = (lst->top_index * (vis - 1)) / (lst->item_count - vis);
        for (int r = 0; r < vis; r++) {
            xtui_putc(sb_x, (int)lst->y + 1 + r, (char)((r == thumb) ? 0xDB : 0xB0), b_attr);
        }
    }
}

bool xtui_list_handle_event(xtui_list_t *lst, const xtui_event_t *ev, bool *activated) {
    if (activated) *activated = false;
    if (lst->item_count <= 0) return false;
    int vis = (int)lst->h - 2;

    if (ev->type == EV_MOUSE_CLICK) {
        if (ev->col >= lst->x && ev->col < lst->x + lst->w &&
            ev->row > lst->y  && ev->row < lst->y + lst->h - 1) {
            int clicked = lst->top_index + ((int)ev->row - (int)lst->y - 1);
            if (clicked < lst->item_count) {
                if (clicked == lst->sel_index && activated) *activated = true;
                lst->sel_index = clicked;
                return true;
            }
        }
        return false;
    }

    if (!lst->focused) return false;

    switch (ev->type) {
        case EV_KEY_UP:    if (lst->sel_index > 0) lst->sel_index--; return true;
        case EV_KEY_DOWN:  if (lst->sel_index + 1 < lst->item_count) lst->sel_index++; return true;
        case EV_KEY_PGUP:  lst->sel_index -= vis; if (lst->sel_index < 0) lst->sel_index = 0; return true;
        case EV_KEY_PGDN:  lst->sel_index += vis; if (lst->sel_index >= lst->item_count) lst->sel_index = lst->item_count - 1; return true;
        case EV_KEY_HOME:  lst->sel_index = 0; return true;
        case EV_KEY_END:   lst->sel_index = lst->item_count - 1; return true;
        case EV_KEY_ENTER: if (activated) *activated = true; return true;
        default:           return false;
    }
}

void xtui_message_box(const char *title, const char *line1, const char *line2) {
    int w = 44, h = 7;
    int x = ((int)scr_cols - w) / 2;
    int y = ((int)scr_rows - h) / 2;
    uint8_t attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE);
    xtui_fill_rect(x, y, w, h, ' ', attr);
    xtui_draw_box(x, y, w, h, true, title, attr);
    if (line1) xtui_puts_clipped(x + 2, y + 2, w - 4, line1, attr);
    if (line2) xtui_puts_clipped(x + 2, y + 3, w - 4, line2, attr);
    xtui_puts(x + (w - 10) / 2, y + 5, "[ Enter ]", XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
    xtui_refresh();
    xtui_event_t ev;
    while (true) {
        if (xtui_poll_event(&ev) && (ev.type == EV_KEY_ENTER || ev.type == EV_KEY_ESC || ev.type == EV_MOUSE_CLICK)) break;
    }
}

/* Standard ANSI SGR color indices 0..7 (bit 3 = bold/bright attribute) */
static const uint8_t ansi_base[8] = {
    30, /* 0: Black   */
    34, /* 1: Blue    */
    32, /* 2: Green   */
    36, /* 3: Cyan    */
    31, /* 4: Red     */
    35, /* 5: Magenta */
    33, /* 6: Brown/Yellow */
    37  /* 7: White/Silver */
};

static char span_buf[128];
static char esc[32];

void xtui_refresh(void) {
    uint8_t cur_attr = 0xFF;

    uint8_t mx = (prev_mx < scr_cols) ? prev_mx : 0;
    uint8_t my = (prev_my < scr_rows) ? prev_my : 0;
    uint8_t saved_attr = cur_buf[my][mx].attr;
    cur_buf[my][mx].attr ^= 0x77U;

    for (uint8_t r = 0; r < scr_rows; r++) {
        uint8_t c = 0;
        while (c < scr_cols) {
            if (cur_buf[r][c].ch == prev_buf[r][c].ch && cur_buf[r][c].attr == prev_buf[r][c].attr) {
                c++;
                continue;
            }

            snprintf(esc, sizeof(esc), "\x1b[%u;%uH", (unsigned)(r + 1), (unsigned)(c + 1));
            out_str(esc);

            int slen = 0;
            while (c < scr_cols && slen < 120 &&
                   (cur_buf[r][c].ch != prev_buf[r][c].ch || cur_buf[r][c].attr != prev_buf[r][c].attr)) {
                uint8_t a = cur_buf[r][c].attr;
                if (a != cur_attr) {
                    if (slen > 0) {
                        span_buf[slen] = '\0';
                        out_str(span_buf);
                        slen = 0;
                    }
                    cur_attr = a;
                    uint8_t fg = a & 0x0FU;
                    uint8_t bg = (a >> 4) & 0x07U;
                    if (fg >= 8) {
                        snprintf(esc, sizeof(esc), "\x1b[1;%u;%um",
                                 (unsigned)ansi_base[fg & 0x07U],
                                 (unsigned)(ansi_base[bg] + 10U));
                    } else {
                        snprintf(esc, sizeof(esc), "\x1b[0;%u;%um",
                                 (unsigned)ansi_base[fg],
                                 (unsigned)(ansi_base[bg] + 10U));
                    }
                    out_str(esc);
                }
                span_buf[slen++] = cur_buf[r][c].ch;
                prev_buf[r][c] = cur_buf[r][c];
                c++;
            }
            if (slen > 0) {
                span_buf[slen] = '\0';
                out_str(span_buf);
            }
        }
    }
    cur_buf[my][mx].attr = saved_attr;
}

bool xtui_poll_event(xtui_event_t *ev) {
    memset(ev, 0, sizeof(*ev));

    /* 1. Check IKBD mouse movement / clicks from low RAM */
    int16_t raw_x = MOUSE_X_RAM;
    int16_t raw_y = MOUSE_Y_RAM;
    uint8_t btns  = MOUSE_BTN_RAM;
    if (raw_x < 0) raw_x = 0;
    if (raw_x > 639) raw_x = 639;
    if (raw_y < 0) raw_y = 0;
    if (raw_y > 479) raw_y = 479;
    {
        uint8_t mc = (uint8_t)(((int32_t)raw_x * (int32_t)scr_cols) / 640);
        uint8_t mr = (uint8_t)(((int32_t)raw_y * (int32_t)scr_rows) / 480);
        if (mc >= scr_cols) mc = (uint8_t)(scr_cols - 1);
        if (mr >= scr_rows) mr = (uint8_t)(scr_rows - 1);
        if ((btns & 0x02U) && !(prev_btn & 0x02U)) {
            prev_mx = mc; prev_my = mr; prev_btn = btns;
            ev->type = EV_MOUSE_CLICK; ev->col = mc; ev->row = mr; ev->btns = btns;
            return true;
        }
        if (mc != prev_mx || mr != prev_my) {
            prev_mx = mc; prev_my = mr; prev_btn = btns;
            ev->type = EV_MOUSE_MOVE; ev->col = mc; ev->row = mr; ev->btns = btns;
            return true;
        }
        prev_btn = btns;
    }

    /* 2. Check keyboard / ANSI escape sequences */
    if (!mcCheckInput()) return false;
    uint8_t ch = (uint8_t)mcInputchar();
    if (ch == '\t') { ev->type = EV_KEY_TAB; return true; }
    if (ch == '\r' || ch == '\n') { ev->type = EV_KEY_ENTER; return true; }
    if (ch == 0x1B) {
        if (!mcCheckInput()) { ev->type = EV_KEY_ESC; return true; }
        uint8_t b1 = (uint8_t)mcInputchar();
        if (b1 == '[' && mcCheckInput()) {
            uint8_t b2 = (uint8_t)mcInputchar();
            if (b2 == 'A') { ev->type = EV_KEY_UP; return true; }
            if (b2 == 'B') { ev->type = EV_KEY_DOWN; return true; }
            if (b2 == 'C') { ev->type = EV_KEY_RIGHT; return true; }
            if (b2 == 'D') { ev->type = EV_KEY_LEFT; return true; }
            if (b2 == 'H') { ev->type = EV_KEY_HOME; return true; }
            if (b2 == 'F') { ev->type = EV_KEY_END; return true; }
            if (b2 == '5' && mcCheckInput()) { (void)mcInputchar(); ev->type = EV_KEY_PGUP; return true; }
            if (b2 == '6' && mcCheckInput()) { (void)mcInputchar(); ev->type = EV_KEY_PGDN; return true; }
        }
        ev->type = EV_KEY_ESC;
        return true;
    }
    ev->type = EV_KEY_CHAR;
    ev->ch   = (char)ch;
    return true;
}
