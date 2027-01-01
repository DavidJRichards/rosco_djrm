#include "xtui.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include "xosera_m68k_api.h"

/* Mouse mirror exposed by kemojo_ikbd TSR in low RAM */
#define MOUSE_X_RAM (*(volatile int16_t *)0x000003F8UL)
#define MOUSE_Y_RAM (*(volatile int16_t *)0x000003FAUL)
#define MOUSE_BTN_RAM (*(volatile uint8_t *)0x000003FCUL)

typedef struct {
    char ch;
    uint8_t attr;
} xtui_cell_t;

static xtui_cell_t cur_buf[XTUI_MAX_ROWS][XTUI_MAX_COLS];
static xtui_cell_t prev_buf[XTUI_MAX_ROWS][XTUI_MAX_COLS];

static uint8_t scr_cols = 80;
static uint8_t scr_rows = 30;
static uint8_t prev_mx = 40;
static uint8_t prev_my = 15;
static uint8_t prev_btn = 0;
static bool init_was_60 = false;

static void out_str(const char *s) {
    mcPrint((char *)s);
}

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

/* Unified custom box & scrollbar character codes (slots 0xF0..0xFD) */
enum {
    GLYPH_TL_S = 0xF0, /* ┌ */
    GLYPH_TR_S = 0xF1, /* ┐ */
    GLYPH_BL_S = 0xF2, /* └ */
    GLYPH_BR_S = 0xF3, /* ┘ */
    GLYPH_HZ_S = 0xF4, /* ─ */
    GLYPH_VT_S = 0xF5, /* │ */
    GLYPH_TL_D = 0xF6, /* ╔ */
    GLYPH_TR_D = 0xF7, /* ╗ */
    GLYPH_BL_D = 0xF8, /* ╚ */
    GLYPH_BR_D = 0xF9, /* ╝ */
    GLYPH_HZ_D = 0xFA, /* ═ */
    GLYPH_VT_D = 0xFB, /* ║ */
    GLYPH_SB_T = 0xFC, /* █ scrollbar thumb */
    GLYPH_SB_B = 0xFD  /* ░ scrollbar track */
};

#define NUM_BOX_GLYPHS 14
/* 14 custom 8x16 glyphs for 30-row mode (Font 0 at XR_TILE_ADDR) */
static const uint8_t glyphs_8x16[NUM_BOX_GLYPHS][16] = {
    /* 0xF0: ┌ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
    /* 0xF1: ┐ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
    /* 0xF2: └ */ {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF3: ┘ */ {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF4: ─ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF5: │ */ {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
    /* 0xF6: ╔ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x20, 0x20, 0x20, 0x2F, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28},
    /* 0xF7: ╗ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x08, 0x08, 0x08, 0xE8, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28},
    /* 0xF8: ╚ */ {0x28, 0x28, 0x28, 0x28, 0x28, 0x2F, 0x20, 0x20, 0x20, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF9: ╝ */ {0x28, 0x28, 0x28, 0x28, 0x28, 0xE8, 0x08, 0x08, 0x08, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xFA: ═ */ {0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xFB: ║ */ {0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28},
    /* 0xFC: █ */ {0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E},
    /* 0xFD: ░ */ {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA}};

/* 14 custom 8x8 glyphs for 60-row mode (Font 1 at XR_TILE_ADDR + 0x0800) */
static const uint8_t glyphs_8x8[NUM_BOX_GLYPHS][8] = {/* 0xF0: ┌ */ {0x00, 0x00, 0x00, 0x1F, 0x10, 0x10, 0x10, 0x10},
                                                      /* 0xF1: ┐ */ {0x00, 0x00, 0x00, 0xF0, 0x10, 0x10, 0x10, 0x10},
                                                      /* 0xF2: └ */ {0x10, 0x10, 0x10, 0x1F, 0x00, 0x00, 0x00, 0x00},
                                                      /* 0xF3: ┘ */ {0x10, 0x10, 0x10, 0xF0, 0x00, 0x00, 0x00, 0x00},
                                                      /* 0xF4: ─ */ {0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00},
                                                      /* 0xF5: │ */ {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
                                                      /* 0xF6: ╔ */ {0x00, 0x00, 0x3F, 0x20, 0x2F, 0x28, 0x28, 0x28},
                                                      /* 0xF7: ╗ */ {0x00, 0x00, 0xF8, 0x08, 0xE8, 0x28, 0x28, 0x28},
                                                      /* 0xF8: ╚ */ {0x28, 0x28, 0x2F, 0x20, 0x3F, 0x00, 0x00, 0x00},
                                                      /* 0xF9: ╝ */ {0x28, 0x28, 0xE8, 0x08, 0xF8, 0x00, 0x00, 0x00},
                                                      /* 0xFA: ═ */ {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0x00},
                                                      /* 0xFB: ║ */ {0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28},
                                                      /* 0xFC: █ */ {0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E},
                                                      /* 0xFD: ░ */ {0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA}};

static uint16_t saved_tile_words[NUM_BOX_GLYPHS][8];

static bool glyphs_saved = false;

static void install_box_glyphs(bool mode_60) {
    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR == 0) return;
    xv_prep();

    uint16_t base_addr = mode_60 ? (uint16_t)(XR_TILE_ADDR + 0x0800U) : (uint16_t)XR_TILE_ADDR;
    uint16_t words_glyph = mode_60 ? 4U : 8U;

    for (uint16_t g = 0; g < NUM_BOX_GLYPHS; g++) {
        uint16_t addr = (uint16_t)(base_addr + ((0xF0U + g) * words_glyph));
        if (!glyphs_saved) {
            xmem_getw_next_addr(addr);
            for (uint16_t w = 0; w < words_glyph; w++) {
                saved_tile_words[g][w] = xmem_getw_next();
            }
        }
        xmem_setw_next_addr(addr);
        for (uint16_t w = 0; w < words_glyph; w++) {
            uint8_t hi = mode_60 ? glyphs_8x8[g][w * 2U] : glyphs_8x16[g][w * 2U];
            uint8_t lo = mode_60 ? glyphs_8x8[g][w * 2U + 1U] : glyphs_8x16[g][w * 2U + 1U];
            xmem_setw_next((uint16_t)(((uint16_t)hi << 8) | (uint16_t)lo));
        }
    }
    glyphs_saved = true;
}

static void restore_box_glyphs(void) {
    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR == 0 || !glyphs_saved) return;
    xv_prep();

    uint16_t base_addr = init_was_60 ? (uint16_t)(XR_TILE_ADDR + 0x0800U) : (uint16_t)XR_TILE_ADDR;
    uint16_t words_glyph = init_was_60 ? 4U : 8U;

    for (uint16_t g = 0; g < NUM_BOX_GLYPHS; g++) {
        uint16_t addr = (uint16_t)(base_addr + ((0xF0U + g) * words_glyph));
        xmem_setw_next_addr(addr);
        for (uint16_t w = 0; w < words_glyph; w++) {
            xmem_setw_next(saved_tile_words[g][w]);
        }
    }
}

void xtui_init(void) {
    scr_cols = 80;
    scr_rows = 30;

    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR != 0) {
        xv_prep();
        uint16_t vw = xosera_vid_width();
        uint16_t tc = xreg_getw(PA_TILE_CTRL);
        init_was_60 = ((tc & 0x000FU) == 0x0007U);
        scr_cols = (vw >= 800) ? 106 : 80;
        scr_rows = init_was_60 ? 60 : 30;
    }

    install_box_glyphs(init_was_60);

    memset(prev_buf, 0xFF, sizeof(prev_buf));
    xtui_clear(XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK));

    out_str(init_was_60 ? "\x1b)\x1b[0m\x1b[?7l\x1b[?25l\x1b[2J\x1b[H" : "\x1b(\x1b[0m\x1b[?7l\x1b[?25l\x1b[2J\x1b[H");
}

void xtui_shutdown(void) {
    restore_box_glyphs();
    out_str(init_was_60 ? "\x1b)\x1b[0;37;40m\x1b[?7h\x1b[?25h\x1b[2J\x1b[1;1H"
                        : "\x1b(\x1b[0;37;40m\x1b[?7h\x1b[?25h\x1b[2J\x1b[1;1H");
}

uint8_t xtui_cols(void) {
    return scr_cols;
}
uint8_t xtui_rows(void) {
    return scr_rows;
}

void xtui_clear(uint8_t attr) {
    for (uint8_t r = 0; r < scr_rows; r++) {
        for (uint8_t c = 0; c < scr_cols; c++) {
            cur_buf[r][c].ch = ' ';
            cur_buf[r][c].attr = attr;
        }
    }
}

void xtui_putc(int x, int y, char ch, uint8_t attr) {
    if (x < 0 || y < 0 || x >= (int)scr_cols || y >= (int)scr_rows) return;
    uint8_t uc = (uint8_t)ch;
    if (!((uc >= 0x20U && uc <= 0x7EU) || (uc >= 0xF0U && uc <= 0xFDU))) {
        uc = ' ';
    }
    cur_buf[y][x].ch = (char)uc;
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

    char tl = (char)(dbl ? GLYPH_TL_D : GLYPH_TL_S);
    char tr = (char)(dbl ? GLYPH_TR_D : GLYPH_TR_S);
    char bl = (char)(dbl ? GLYPH_BL_D : GLYPH_BL_S);
    char br = (char)(dbl ? GLYPH_BR_D : GLYPH_BR_S);
    char hz = (char)(dbl ? GLYPH_HZ_D : GLYPH_HZ_S);
    char vt = (char)(dbl ? GLYPH_VT_D : GLYPH_VT_S);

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
    if (title && title[0] != '\0') {
        int max_t = w - 4;
        if (max_t > 2) {
            char tbuf[128];
            int tlen = (int)strlen(title);
            if (tlen > max_t) {
                if (strncmp(title, "HOST:", 5) == 0 && max_t > 10) {
                    int keep = max_t - 8; /* "HOST:..." = 8 chars */
                    snprintf(tbuf, sizeof(tbuf), "HOST:...%s", title + tlen - keep);
                } else if (max_t > 5) {
                    int keep = max_t - 3; /* "..." = 3 chars */
                    snprintf(tbuf, sizeof(tbuf), "...%s", title + tlen - keep);
                } else {
                    strncpy(tbuf, title, (size_t)max_t);
                    tbuf[max_t] = '\0';
                }
                title = tbuf;
            }
            xtui_puts_clipped(x + 2, y, max_t, title, attr);
        }
    }
}

void xtui_draw_hline(int x, int y, int w, bool dbl, uint8_t attr) {
    char hz = (char)(dbl ? GLYPH_HZ_D : GLYPH_HZ_S);
    for (int c = x; c < x + w; c++)
        xtui_putc(c, y, hz, attr);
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
        int ry = (int)lst->y + 1 + r;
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
        int sb_x = (int)lst->x + (int)lst->w - 1;
        int thumb = (lst->top_index * (vis - 1)) / (lst->item_count - vis);
        for (int r = 0; r < vis; r++) {
            xtui_putc(sb_x, (int)lst->y + 1 + r, (char)((r == thumb) ? GLYPH_SB_T : GLYPH_SB_B), b_attr);
        }
    }
}

bool xtui_list_handle_event(xtui_list_t *lst, const xtui_event_t *ev, bool *activated) {
    if (activated) *activated = false;
    if (lst->item_count <= 0) return false;
    int vis = (int)lst->h - 2;

    if (ev->type == EV_MOUSE_CLICK) {
        if (ev->col >= lst->x && ev->col < lst->x + lst->w && ev->row > lst->y && ev->row < lst->y + lst->h - 1) {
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
    case EV_KEY_UP:
        if (lst->sel_index > 0) lst->sel_index--;
        return true;
    case EV_KEY_DOWN:
        if (lst->sel_index + 1 < lst->item_count) lst->sel_index++;
        return true;
    case EV_KEY_PGUP:
        lst->sel_index -= vis;
        if (lst->sel_index < 0) lst->sel_index = 0;
        return true;
    case EV_KEY_PGDN:
        lst->sel_index += vis;
        if (lst->sel_index >= lst->item_count) lst->sel_index = lst->item_count - 1;
        return true;
    case EV_KEY_HOME:
        lst->sel_index = 0;
        return true;
    case EV_KEY_END:
        lst->sel_index = lst->item_count - 1;
        return true;
    case EV_KEY_ENTER:
        if (activated) *activated = true;
        return true;
    default:
        return false;
    }
}

void xtui_message_box(const char *title, const char *line1, const char *line2) {
    int w = 44, h = 7;
    int x = ((int)scr_cols - w) / 2;
    int y = ((int)scr_rows - h) / 2;
    uint8_t box_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK);
    uint8_t txt_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
    uint8_t btn_bar = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t btn_key = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN);

    xtui_fill_rect(x, y, w, h, ' ', txt_attr);
    xtui_draw_box(x, y, w, h, true, title, box_attr);
    if (line1) xtui_puts_clipped(x + 2, y + 2, w - 4, line1, txt_attr);
    if (line2) xtui_puts_clipped(x + 2, y + 3, w - 4, line2, txt_attr);
    int bx = x + (w - 9) / 2;
    xtui_puts(bx, y + 5, "  ", btn_bar);
    xtui_puts(bx + 2, y + 5, "Enter", btn_key);
    xtui_puts(bx + 7, y + 5, "  ", btn_bar);
    xtui_refresh();
    xtui_event_t ev;
    while (true) {
        if (xtui_poll_event(&ev) && (ev.type == EV_KEY_ENTER || ev.type == EV_KEY_ESC || ev.type == EV_MOUSE_CLICK))
            break;
    }
}

bool xtui_confirm_box(const char *title, const char *line1, const char *line2) {
    int w = 48, h = 7;
    int x = ((int)scr_cols - w) / 2;
    int y = ((int)scr_rows - h) / 2;
    uint8_t box_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK);
    uint8_t txt_attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
    uint8_t yes_bar = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t yes_key = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN);
    uint8_t no_bar = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_SILVER);

    xtui_fill_rect(x, y, w, h, ' ', txt_attr);
    xtui_draw_box(x, y, w, h, true, title, box_attr);
    if (line1) xtui_puts_clipped(x + 2, y + 2, w - 4, line1, txt_attr);
    if (line2) xtui_puts_clipped(x + 2, y + 3, w - 4, line2, txt_attr);
    int yes_x = x + (w / 2) - 10;
    int no_x = x + (w / 2) + 3;
    xtui_puts(yes_x, y + 5, "  ", yes_bar);
    xtui_puts(yes_x + 2, y + 5, "Y", yes_key);
    xtui_puts(yes_x + 3, y + 5, "es  ", yes_bar);
    xtui_puts(no_x, y + 5, "  No  ", no_bar);
    xtui_refresh();

    xtui_event_t ev;
    while (true) {
        if (!xtui_poll_event(&ev)) continue;
        if (ev.type == EV_KEY_ENTER || (ev.type == EV_KEY_CHAR && (ev.ch == 'y' || ev.ch == 'Y'))) return true;
        if (ev.type == EV_KEY_ESC || (ev.type == EV_KEY_CHAR && (ev.ch == 'n' || ev.ch == 'N'))) return false;
        if (ev.type == EV_MOUSE_CLICK && ev.row == (uint8_t)(y + 5)) {
            if (ev.col >= (uint8_t)yes_x && ev.col < (uint8_t)(yes_x + 7)) return true;
            if (ev.col >= (uint8_t)no_x && ev.col < (uint8_t)(no_x + 6)) return false;
        }
        if (ev.type == EV_MOUSE_MOVE) xtui_refresh();
    }
}

bool xtui_input_box(const char *title, const char *prompt, char *buf, int max_len) {
    int w = 48, h = 7;
    int x = ((int)scr_cols - w) / 2;
    int y = ((int)scr_rows - h) / 2;
    uint8_t box_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK);
    uint8_t txt_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
    uint8_t key_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK);
    uint8_t field = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    int len = (int)strlen(buf);
    int field_w = w - 4;

    xtui_event_t ev;
    while (true) {
        xtui_fill_rect(x, y, w, h, ' ', txt_attr);
        xtui_draw_box(x, y, w, h, true, title, box_attr);
        if (prompt) xtui_puts_clipped(x + 2, y + 2, w - 4, prompt, txt_attr);
        xtui_puts_clipped(x + 2, y + 3, field_w, buf, field);
        if (len < field_w) xtui_putc(x + 2 + len, y + 3, '_', field);
        xtui_puts(x + 2, y + 5, "Enter", key_attr);
        xtui_puts(x + 7, y + 5, " OK   ", txt_attr);
        xtui_puts(x + 13, y + 5, "Esc", key_attr);
        xtui_puts(x + 16, y + 5, " Cancel", txt_attr);
        xtui_refresh();

        while (!xtui_poll_event(&ev)) {
        }
        if (ev.type == EV_KEY_ENTER) return (len > 0);
        if (ev.type == EV_KEY_ESC) return false;
        if (ev.type == EV_KEY_CHAR) {
            uint8_t ch = (uint8_t)ev.ch;
            if ((ch == 0x08 || ch == 0x7F) && len > 0) {
                buf[--len] = '\0';
            } else if (ch >= 32 && ch < 127 && len + 1 < max_len) {
                buf[len++] = (char)ch;
                buf[len] = '\0';
            }
        }
    }
}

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
                        snprintf(esc, sizeof(esc), "\x1b[1;%u;%um", (unsigned)ansi_base[fg & 0x07U],
                                 (unsigned)(ansi_base[bg] + 10U));
                    } else {
                        snprintf(esc, sizeof(esc), "\x1b[0;%u;%um", (unsigned)ansi_base[fg],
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

    /* Drain DUART Channel B via IKBD TSR first so MOUSE_X/Y_RAM are up-to-date */
    bool has_key = mcCheckInput();

    /* 1. Check IKBD mouse movement / clicks from low RAM */
    int16_t raw_x = MOUSE_X_RAM;
    int16_t raw_y = MOUSE_Y_RAM;
    uint8_t btns = MOUSE_BTN_RAM;
    if (raw_x < 0) raw_x = 0;
    if (raw_x > 639) raw_x = 639;
    if (raw_y < 0) raw_y = 0;
    if (raw_y > 479) raw_y = 479;
    {
        uint8_t mc = (uint8_t)(((int32_t)raw_x * (int32_t)scr_cols) / 640);
        uint8_t mr = (uint8_t)(((int32_t)raw_y * (int32_t)scr_rows) / 480);
        if (mc >= scr_cols) mc = (uint8_t)(scr_cols - 1);
        if (mr >= scr_rows) mr = (uint8_t)(scr_rows - 1);
        bool left_down = ((btns & 0x02U) != 0);
        bool left_latch = ((btns & 0x80U) != 0);
        if (left_latch) {
            MOUSE_BTN_RAM = (uint8_t)(btns & ~0x80U);
        }
        if ((left_down && !(prev_btn & 0x02U)) || left_latch) {
            prev_mx = mc;
            prev_my = mr;
            prev_btn = (uint8_t)(btns & 0x03U);
            ev->type = EV_MOUSE_CLICK;
            ev->col = mc;
            ev->row = mr;
            ev->btns = (uint8_t)(btns & 0x03U);
            return true;
        }
        if (mc != prev_mx || mr != prev_my) {
            prev_mx = mc;
            prev_my = mr;
            prev_btn = btns;
            ev->type = EV_MOUSE_MOVE;
            ev->col = mc;
            ev->row = mr;
            ev->btns = btns;
            return true;
        }
        prev_btn = btns;
    }

    /* 2. Check keyboard / ANSI escape sequences */
    if (!mcCheckInput()) return false;
    uint8_t ch = (uint8_t)mcInputchar();
    if (ch == '\t') {
        ev->type = EV_KEY_TAB;
        return true;
    }
    if (ch == '\r' || ch == '\n') {
        ev->type = EV_KEY_ENTER;
        return true;
    }
    if (ch == 0x1B) {
        /* Give IKBD / serial a brief window to push '[' and final CSI byte */
        for (int w = 0; w < 5 && !mcCheckInput(); w++)
            mcBusywait(500);
        if (!mcCheckInput()) {
            ev->type = EV_KEY_ESC;
            return true;
        }
        uint8_t b1 = (uint8_t)mcInputchar();
        if (b1 == '[') {
            for (int w = 0; w < 5 && !mcCheckInput(); w++)
                mcBusywait(500);
            if (mcCheckInput()) {
                uint8_t b2 = (uint8_t)mcInputchar();
                if (b2 == 'A') {
                    ev->type = EV_KEY_UP;
                    return true;
                }
                if (b2 == 'B') {
                    ev->type = EV_KEY_DOWN;
                    return true;
                }
                if (b2 == 'C') {
                    ev->type = EV_KEY_RIGHT;
                    return true;
                }
                if (b2 == 'D') {
                    ev->type = EV_KEY_LEFT;
                    return true;
                }
                if (b2 == 'H') {
                    ev->type = EV_KEY_HOME;
                    return true;
                }
                if (b2 == 'F') {
                    ev->type = EV_KEY_END;
                    return true;
                }
                if (b2 == '5') {
                    for (int w = 0; w < 5 && !mcCheckInput(); w++)
                        mcBusywait(500);
                    if (mcCheckInput()) (void)mcInputchar();
                    ev->type = EV_KEY_PGUP;
                    return true;
                }
                if (b2 == '6') {
                    for (int w = 0; w < 5 && !mcCheckInput(); w++)
                        mcBusywait(500);
                    if (mcCheckInput()) (void)mcInputchar();
                    ev->type = EV_KEY_PGDN;
                    return true;
                }
            }
        }
        /* Ignore partial/unknown escape sequence rather than triggering a false Quit! */
        return false;
    }
    ev->type = EV_KEY_CHAR;
    ev->ch = (char)ch;
    return true;
}
