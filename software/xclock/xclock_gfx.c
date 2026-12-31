#include <string.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include "xclock_gfx.h"

/* 320 * 240 / 2 = 38,400 bytes (4-bpp packed nibbles, aligned for 16-bit word writes) */
static uint8_t fb[GFX_W * GFX_H / 2] __attribute__((aligned(4)));

/* 12-bit XRGB palette (0x0RGB) */
static const uint16_t pal16[16] = {
    0x0000, /*  0: Black */
    0x0006, /*  1: Deep Navy */
    0x0060, /*  2: Dark Green */
    0x0066, /*  3: Teal */
    0x0600, /*  4: Maroon */
    0x0606, /*  5: Purple */
    0x0650, /*  6: Olive */
    0x0AAA, /*  7: Silver */
    0x0555, /*  8: Dark Gray */
    0x026F, /*  9: Royal Blue */
    0x02E4, /* 10: Bright Green */
    0x02EE, /* 11: Cyan */
    0x0F32, /* 12: Bright Red */
    0x0E3E, /* 13: Magenta */
    0x0FE2, /* 14: Gold / Yellow */
    0x0FFF  /* 15: Crisp White */
};

/* Complete 5x7 font covering digits, A-Z uppercase, and punctuation */
static const uint8_t font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /*  0: ' ' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /*  1: '-' */
    {0x00, 0x00, 0x36, 0x00, 0x00}, /*  2: ':' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /*  3: '.' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /*  4: '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /*  5: ')' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /*  6: '/' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /*  7: '[' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /*  8: ']' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /*  9: '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* 10: '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* 11: '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* 12: '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* 13: '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* 14: '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* 15: '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* 16: '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* 17: '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* 18: '9' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 19: 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 20: 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 21: 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 22: 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 23: 'E' */
    {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 24: 'F' */
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 25: 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 26: 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 27: 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 28: 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 29: 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 30: 'L' */
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 31: 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 32: 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 33: 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 34: 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 35: 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 36: 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 37: 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 38: 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 39: 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 40: 'V' */
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 41: 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 42: 'X' */
    {0x07, 0x08, 0x70, 0x08, 0x07}, /* 43: 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 44: 'Z' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}  /* 45: '+' */
};

static int glyph_index(char c) {
    if (c == ' ') return 0;
    if (c == '-') return 1;
    if (c == ':') return 2;
    if (c == '.') return 3;
    if (c == '(') return 4;
    if (c == ')') return 5;
    if (c == '/') return 6;
    if (c == '[') return 7;
    if (c == ']') return 8;
    if (c == '+') return 45;
    if (c >= '0' && c <= '9') return 9 + (c - '0');
    if (c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
    if (c >= 'A' && c <= 'Z') return 19 + (c - 'A');
    return 0;
}

void gfx_clear(uint8_t col) {
    uint8_t packed = (uint8_t)(((col & 0x0FU) << 4) | (col & 0x0FU));
    memset(fb, packed, sizeof(fb));
}

void gfx_pset(int x, int y, uint8_t col) {
    if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H) return;
    uint32_t idx = (uint32_t)y * (GFX_W / 2) + ((uint32_t)x >> 1);
    uint8_t c = col & 0x0FU;
    if ((x & 1) == 0) {
        fb[idx] = (uint8_t)((fb[idx] & 0x0FU) | (c << 4));
    } else {
        fb[idx] = (uint8_t)((fb[idx] & 0xF0U) | c);
    }
}

void gfx_init_320x240_4bpp(uint16_t *saved_width, uint16_t *saved_tile_ctrl) {
    xv_prep();
    if (saved_width) *saved_width = xosera_vid_width();
    if (saved_tile_ctrl) *saved_tile_ctrl = xreg_getw(PA_TILE_CTRL);

    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(PA_GFX_CTRL, 0x0080); /* Blank Playfield A during setup */
    xreg_setw(PB_GFX_CTRL, 0x0080); /* Blank Playfield B */
    xreg_setw(VID_CTRL, 0x0000);    /* Border color = index 0 (Black) */

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++) {
        xmem_setw_next(pal16[i]);
    }

    xm_setbl(SYS_CTRL, 0x0F);

    uint16_t w = xosera_vid_width();
    uint16_t left_margin = (w > 640) ? (uint16_t)((w - 640) / 2) : 0;
    xreg_setw(VID_LEFT, left_margin);
    xreg_setw(VID_RIGHT, left_margin + 640);

    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, GFX_W / 4); /* 80 words per line = 320 pixels at 4-bpp */
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    /* PA_GFX_CTRL: Bitmap=1 (0x0040), 4-bpp=01 (0x0010), H_REPEAT=1 (0x0004), V_REPEAT=1 (0x0001) = 0x0055 */
    //    xreg_setw(PA_GFX_CTRL, 0x0055);
    xreg_setw(PA_GFX_CTRL, 0x0080);
}

void gfx_restore_console(uint16_t saved_width, uint16_t saved_tile_ctrl) {
    static const uint16_t ansi_colors[16] = {0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
                                             0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff};

    xv_prep();
    xm_setbh(SYS_CTRL, 0x07);
    xreg_setw(COPP_CTRL, 0x0000);
    xm_setbl(INT_CTRL, INT_CTRL_CLEAR_ALL_F);

    xwait_not_vblank();
    xwait_vblank();

    uint16_t w = (saved_width >= 640) ? saved_width : xosera_vid_width();
    xreg_setw(VID_CTRL, 0x0008);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, w);

    xreg_setw(PA_GFX_CTRL, 0x0000);
    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, w / 8);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);
    xreg_setw(PB_GFX_CTRL, 0x0080);

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++) {
        xmem_setw_next(ansi_colors[i]);
    }

    while (mcCheckchar()) {
        mcReadchar();
    }
    mcPrint("\033c");
    if ((saved_tile_ctrl & 0x000F) == 0x0007) {
        mcPrint("\033)\033[2J\033[H");
    }
}

void gfx_line(int x0, int y0, int x1, int y1, uint8_t col) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    while (1) {
        gfx_pset(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err << 1;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx_thick_line(int x0, int y0, int x1, int y1, uint8_t col) {
    gfx_line(x0, y0, x1, y1, col);
    gfx_line(x0 + 1, y0, x1 + 1, y1, col);
    gfx_line(x0, y0 + 1, x1, y1 + 1, col);
    gfx_line(x0 - 1, y0, x1 - 1, y1, col);
    gfx_line(x0, y0 - 1, x1, y1 - 1, col);
}

void gfx_circle(int cx, int cy, int r, uint8_t col) {
    int x = r, y = 0;
    int err = 1 - x;
    while (x >= y) {
        gfx_pset(cx + x, cy + y, col);
        gfx_pset(cx + y, cy + x, col);
        gfx_pset(cx - y, cy + x, col);
        gfx_pset(cx - x, cy + y, col);
        gfx_pset(cx - x, cy - y, col);
        gfx_pset(cx - y, cy - x, col);
        gfx_pset(cx + y, cy - x, col);
        gfx_pset(cx + x, cy - y, col);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

void gfx_fill_circle(int cx, int cy, int r, uint8_t col) {
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) {
                gfx_pset(cx + dx, cy + dy, col);
            }
        }
    }
}

void gfx_fill_rect(int x, int y, int w, int h, uint8_t col) {
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            gfx_pset(px, py, col);
        }
    }
}

void gfx_draw_rect(int x, int y, int w, int h, uint8_t col) {
    gfx_line(x, y, x + w - 1, y, col);
    gfx_line(x, y + h - 1, x + w - 1, y + h - 1, col);
    gfx_line(x, y, x, y + h - 1, col);
    gfx_line(x + w - 1, y, x + w - 1, y + h - 1, col);
}

void gfx_draw_char_5x7(int x, int y, char ch, uint8_t fg, uint8_t bg, int scale) {
    int idx = glyph_index(ch);
    for (int col = 0; col < 5; col++) {
        uint8_t bits = font5x7[idx][col];
        for (int row = 0; row < 7; row++) {
            uint8_t c = ((bits >> row) & 1U) ? fg : bg;
            if (c != 0xFF) {
                gfx_fill_rect(x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

void gfx_draw_str_5x7(int x, int y, const char *s, uint8_t fg, uint8_t bg, int scale) {
    int adv = 6 * scale;
    while (*s) {
        gfx_draw_char_5x7(x, y, *s++, fg, bg, scale);
        x += adv;
    }
}

void gfx_present(void) {
    xv_prep();
    xwait_not_vblank();
    xwait_vblank();

    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);

    const uint16_t *wptr = (const uint16_t *)(const void *)fb;
    uint32_t words = (GFX_W * GFX_H) / 4;
    for (uint32_t i = 0; i < words; i++) {
        xm_setw(DATA, *wptr++);
    }
    xreg_setw(PA_GFX_CTRL, 0x0055);
}

static uint8_t bg_fb[GFX_W * GFX_H / 2] __attribute__((aligned(4)));

void gfx_save_background(void) {
    memcpy(bg_fb, fb, sizeof(fb));
}

void gfx_restore_rect(int x, int y, int w, int h) {
    int x0 = (x < 0) ? 0 : (x & ~1);
    int x1 = (x + w > GFX_W) ? GFX_W : ((x + w + 1) & ~1);
    int y0 = (y < 0) ? 0 : y;
    int y1 = (y + h > GFX_H) ? GFX_H : (y + h);
    size_t row_bytes = (size_t)((x1 - x0) >> 1);

    for (int py = y0; py < y1; py++) {
        size_t off = (size_t)py * (GFX_W / 2) + (size_t)(x0 >> 1);
        memcpy(&fb[off], &bg_fb[off], row_bytes);
    }
}

void gfx_present_rect(int x, int y, int w, int h) {
    int x0 = (x < 0) ? 0 : (x & ~3); /* Align to 4-pixel (16-bit word) boundary */
    int x1 = (x + w > GFX_W) ? GFX_W : ((x + w + 3) & ~3);
    int y0 = (y < 0) ? 0 : y;
    int y1 = (y + h > GFX_H) ? GFX_H : (y + h);
    uint16_t words_per_row = (uint16_t)((x1 - x0) >> 2);

    xv_prep();
    xwait_not_vblank();
    xwait_vblank();
    xm_setw(WR_INCR, 0x0001);

    for (int py = y0; py < y1; py++) {
        uint16_t vram_addr = (uint16_t)(py * (GFX_W / 4) + (x0 >> 2));
        xm_setw(WR_ADDR, vram_addr);
        const uint16_t *wptr = (const uint16_t *)(const void *)&fb[py * (GFX_W / 2) + (x0 >> 1)];
        for (uint16_t i = 0; i < words_per_row; i++) {
            xm_setw(DATA, *wptr++);
        }
    }
}

void gfx_save_rect(int x, int y, int w, int h) {
    int x0 = (x < 0) ? 0 : (x & ~1);
    int x1 = (x + w > GFX_W) ? GFX_W : ((x + w + 1) & ~1);
    int y0 = (y < 0) ? 0 : y;
    int y1 = (y + h > GFX_H) ? GFX_H : (y + h);
    size_t row_bytes = (size_t)((x1 - x0) >> 1);

    for (int py = y0; py < y1; py++) {
        size_t off = (size_t)py * (GFX_W / 2) + (size_t)(x0 >> 1);
        memcpy(&bg_fb[off], &fb[off], row_bytes);
    }
}
