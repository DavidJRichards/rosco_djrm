#include "kaleido_hud.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* Compact 8x8 glyphs for ASCII 32..95 (Space .. '_') */
static const uint8_t font8x8[64][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00}, /* '!' */
    {0x6C, 0x6C, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00}, /* '"' */
    {0x6C, 0x6C, 0xFE, 0x6C, 0xFE, 0x6C, 0x6C, 0x00}, /* '#' */
    {0x18, 0x3E, 0x60, 0x3C, 0x06, 0x7C, 0x18, 0x00}, /* '$' */
    {0x00, 0xC6, 0xCC, 0x18, 0x30, 0x66, 0xC6, 0x00}, /* '%' */
    {0x38, 0x6C, 0x38, 0x76, 0xDC, 0xCC, 0x76, 0x00}, /* '&' */
    {0x18, 0x18, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00}, /* ''' */
    {0x0C, 0x18, 0x30, 0x30, 0x30, 0x18, 0x0C, 0x00}, /* '(' */
    {0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x18, 0x30, 0x00}, /* ')' */
    {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00}, /* '*' */
    {0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00}, /* '+' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x30}, /* ',' */
    {0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00}, /* '-' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00}, /* '.' */
    {0x06, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0x80, 0x00}, /* '/' */
    {0x7C, 0xC6, 0xCE, 0xD6, 0xE6, 0xC6, 0x7C, 0x00}, /* '0' */
    {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x00}, /* '1' */
    {0x7C, 0xC6, 0x06, 0x1C, 0x30, 0x66, 0xFE, 0x00}, /* '2' */
    {0x7C, 0xC6, 0x06, 0x3C, 0x06, 0xC6, 0x7C, 0x00}, /* '3' */
    {0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x1E, 0x00}, /* '4' */
    {0xFE, 0xC0, 0xFC, 0x06, 0x06, 0xC6, 0x7C, 0x00}, /* '5' */
    {0x38, 0x60, 0xC0, 0xFC, 0xC6, 0xC6, 0x7C, 0x00}, /* '6' */
    {0xFE, 0xC6, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x00}, /* '7' */
    {0x7C, 0xC6, 0xC6, 0x7C, 0xC6, 0xC6, 0x7C, 0x00}, /* '8' */
    {0x7C, 0xC6, 0xC6, 0x7E, 0x06, 0x0C, 0x78, 0x00}, /* '9' */
    {0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x00}, /* ':' */
    {0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x30}, /* ';' */
    {0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00}, /* '<' */
    {0x00, 0x00, 0x7E, 0x00, 0x00, 0x7E, 0x00, 0x00}, /* '=' */
    {0x60, 0x30, 0x18, 0x0C, 0x18, 0x30, 0x60, 0x00}, /* '>' */
    {0x7C, 0xC6, 0x0C, 0x18, 0x18, 0x00, 0x18, 0x00}, /* '?' */
    {0x7C, 0xC6, 0xDE, 0xDE, 0xDE, 0xC0, 0x78, 0x00}, /* '@' */
    {0x38, 0x6C, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6, 0x00}, /* 'A' */
    {0xFC, 0x66, 0x66, 0x7C, 0x66, 0x66, 0xFC, 0x00}, /* 'B' */
    {0x3C, 0x66, 0xC0, 0xC0, 0xC0, 0x66, 0x3C, 0x00}, /* 'C' */
    {0xF8, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0xF8, 0x00}, /* 'D' */
    {0xFE, 0x62, 0x68, 0x78, 0x68, 0x62, 0xFE, 0x00}, /* 'E' */
    {0xFE, 0x62, 0x68, 0x78, 0x68, 0x60, 0xF0, 0x00}, /* 'F' */
    {0x3C, 0x66, 0xC0, 0xC0, 0xCE, 0x66, 0x3E, 0x00}, /* 'G' */
    {0xC6, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6, 0xC6, 0x00}, /* 'H' */
    {0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x00}, /* 'I' */
    {0x1E, 0x06, 0x06, 0x06, 0xC6, 0xC6, 0x7C, 0x00}, /* 'J' */
    {0xE6, 0x66, 0x6C, 0x78, 0x6C, 0x66, 0xE6, 0x00}, /* 'K' */
    {0xF0, 0x60, 0x60, 0x60, 0x62, 0x66, 0xFE, 0x00}, /* 'L' */
    {0xC6, 0xEE, 0xFE, 0xFE, 0xD6, 0xC6, 0xC6, 0x00}, /* 'M' */
    {0xC6, 0xE6, 0xF6, 0xDE, 0xCE, 0xC6, 0xC6, 0x00}, /* 'N' */
    {0x7C, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C, 0x00}, /* 'O' */
    {0xFC, 0x66, 0x66, 0x7C, 0x60, 0x60, 0xF0, 0x00}, /* 'P' */
    {0x7C, 0xC6, 0xC6, 0xC6, 0xD6, 0xDE, 0x7C, 0x06}, /* 'Q' */
    {0xFC, 0x66, 0x66, 0x7C, 0x6C, 0x66, 0xE6, 0x00}, /* 'R' */
    {0x7C, 0xC6, 0xE0, 0x78, 0x0E, 0xC6, 0x7C, 0x00}, /* 'S' */
    {0x7E, 0x7E, 0x5A, 0x18, 0x18, 0x18, 0x3C, 0x00}, /* 'T' */
    {0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x7C, 0x00}, /* 'U' */
    {0xC6, 0xC6, 0xC6, 0xC6, 0x6C, 0x38, 0x10, 0x00}, /* 'V' */
    {0xC6, 0xC6, 0xC6, 0xD6, 0xFE, 0xEE, 0xC6, 0x00}, /* 'W' */
    {0xC6, 0x6C, 0x38, 0x10, 0x38, 0x6C, 0xC6, 0x00}, /* 'X' */
    {0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x3C, 0x00}, /* 'Y' */
    {0xFE, 0xC6, 0x8C, 0x18, 0x32, 0x66, 0xFE, 0x00}, /* 'Z' */
    {0x3C, 0x30, 0x30, 0x30, 0x30, 0x30, 0x3C, 0x00}, /* '[' */
    {0xC0, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x02, 0x00}, /* '\' */
    {0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3C, 0x00}, /* ']' */
    {0x10, 0x38, 0x6C, 0xC6, 0x00, 0x00, 0x00, 0x00}, /* '^' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF}  /* '_' */
};

static const int32_t HUD_SIN_Q1[97] = {
    0,     1072,  2144,  3216,  4286,  5356,  6424,  7490,  8555,  9616,  10676, 11732, 12785, 13835,
    14881, 15924, 16962, 17996, 19024, 20048, 21066, 22078, 23085, 24085, 25080, 26067, 27048, 28021,
    28987, 29946, 30896, 31838, 32768, 33696, 34612, 35519, 36410, 37298, 38176, 39040, 39898, 40746,
    41582, 42404, 43220, 44024, 44816, 45596, 46341, 47118, 47858, 48586, 49302, 50004, 50692, 51368,
    52030, 52678, 53312, 53932, 54538, 55130, 55706, 56268, 56756, 57348, 57866, 58368, 58854, 59326,
    59782, 60222, 60646, 61054, 61446, 61822, 62182, 62526, 62854, 63166, 63460, 63738, 64000, 64246,
    64474, 64686, 64882, 65060, 65222, 65366, 65494, 65606, 65536, 65536, 65536, 65536, 65536};

static uint16_t thumb_sx[96];
static uint32_t thumb_sy_off[72];
static uint8_t thumb_cache[72][96];
static const uint8_t *cached_tex_ptr = NULL;
static const char *cached_src_name = NULL;
static uint8_t hud_frame_div = 0;

static int32_t hud_sin(int a) {
    a %= 384;
    if (a < 0) a += 384;
    if (a < 96) return HUD_SIN_Q1[a];
    if (a < 192) return HUD_SIN_Q1[192 - a];
    if (a < 288) return -HUD_SIN_Q1[a - 192];
    return -HUD_SIN_Q1[384 - a];
}

static int32_t hud_cos(int a) {
    return hud_sin(a + 96);
}

static void draw_char_8x8(uint8_t *fb, int scr_w, int x, int y, char ch, uint8_t fg, uint8_t bg) {
    unsigned char uc = (unsigned char)ch;
    if (uc >= 'a' && uc <= 'z') uc = (unsigned char)(uc - 'a' + 'A');
    if (uc < 32 || uc > 95) uc = '?';
    const uint8_t *glyph = font8x8[uc - 32];

    for (int row = 0; row < 8; row++) {
        uint8_t bits = glyph[row];
        uint8_t *dst = &fb[(y + row) * scr_w + x];
        for (int col = 0; col < 8; col++) {
            *dst++ = (bits & (0x80U >> col)) ? fg : bg;
        }
    }
}

static void draw_str_8x8(uint8_t *fb, int scr_w, int x, int y, const char *s, uint8_t fg, uint8_t bg) {
    while (*s && x <= 104) {
        draw_char_8x8(fb, scr_w, x, y, *s++, fg, bg);
        x += 8;
    }
}

static void draw_line_clipped(uint8_t *fb, int scr_w, int x0, int y0, int x1, int y1, int min_x, int min_y, int max_x,
                              int max_y, uint8_t col) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        if (x0 >= min_x && x0 <= max_x && y0 >= min_y && y0 <= max_y) {
            fb[y0 * scr_w + x0] = col;
        }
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

void hud_init(void) {
    for (int tx = 0; tx < 96; tx++) {
        int sx = (tx * 10) / 3;
        thumb_sx[tx] = (uint16_t)(sx >= 320 ? 319 : sx);
    }
    for (int ty = 0; ty < 72; ty++) {
        int sy = (ty * 10) / 3;
        if (sy >= 240) sy = 239;
        thumb_sy_off[ty] = (uint32_t)sy * 320U;
    }
    cached_tex_ptr = NULL;
    cached_src_name = NULL;
    hud_frame_div = 0;
}

void hud_render(uint8_t *full_fb, const uint8_t *tex_buf, int scr_w, int scr_h, const kaleido_hud_state_t *st) {
    (void)scr_h;
    if (!st->show_hud) return;

    uint8_t fg_hi = 255;
    uint8_t fg_dim = st->bead_mode ? 253 : 200;

    const int box_x = 8;
    const int box_y = 8;
    const int box_w = 96;
    const int box_h = 72;

    static bool prev_bead_mode = false;
    static uint32_t cached_sig = 0;
    const uint32_t *t32 = (const uint32_t *)(const void *)tex_buf;
    uint32_t sig = t32[0] ^ t32[1024] ^ t32[4096] ^ t32[12000];

    /* Refresh cached thumbnail whenever texture contents change or in dynamic Bead Mode */
    if (st->bead_mode || prev_bead_mode || cached_sig != sig || cached_tex_ptr != tex_buf) {
        for (int ty = 0; ty < box_h; ty++) {
            const uint8_t *src_row = &tex_buf[thumb_sy_off[ty]];
            uint8_t *dst_row = thumb_cache[ty];
            for (int tx = 0; tx < box_w; tx++) {
                dst_row[tx] = src_row[thumb_sx[tx]];
            }
        }
        cached_tex_ptr = tex_buf;
        cached_sig = sig;
        prev_bead_mode = st->bead_mode;
    }

    /* Blit 96x72 cached thumbnail into full_fb (24 longs/row) */
    for (int ty = 0; ty < box_h; ty++) {
        memcpy(&full_fb[(box_y + ty) * scr_w + box_x], thumb_cache[ty], box_w);
    }

    /* Border frame */
    for (int x = box_x - 1; x <= box_x + box_w; x++) {
        full_fb[(box_y - 1) * scr_w + x] = fg_dim;
        full_fb[(box_y + box_h) * scr_w + x] = fg_dim;
    }
    for (int y = box_y; y < box_y + box_h; y++) {
        full_fb[y * scr_w + (box_x - 1)] = fg_dim;
        full_fb[y * scr_w + (box_x + box_w)] = fg_dim;
    }

    /* Active wedge overlay */
    int u_mod = st->u_center % 640;
    if (u_mod < 0) u_mod += 640;
    int dir_u = (u_mod >= 320) ? -1 : 1;
    int u0 = (u_mod >= 320) ? (639 - u_mod) : u_mod;

    int v_mod = st->v_center % 480;
    if (v_mod < 0) v_mod += 480;
    int dir_v = (v_mod >= 240) ? -1 : 1;
    int v0 = (v_mod >= 240) ? (479 - v_mod) : v_mod;

    int wedge_steps = (st->sym_mode == 0) ? 64 : (st->sym_mode == 1) ? 48 : 32;
    int a1 = st->angle_384;
    int a2 = st->angle_384 + wedge_steps;

    int r_tex = (int)((94L * st->zoom_fp) >> 16);
    int u1 = u0 + dir_u * (int)((r_tex * hud_cos(a1)) >> 16);
    int v1 = v0 + dir_v * (int)((r_tex * hud_sin(a1)) >> 16);
    int u2 = u0 + dir_u * (int)((r_tex * hud_cos(a2)) >> 16);
    int v2 = v0 + dir_v * (int)((r_tex * hud_sin(a2)) >> 16);

    /* Fold wedge endpoints at texture edges just like wrap_u / wrap_v_row */
    if (u1 < 0)
        u1 = -u1;
    else if (u1 >= 320)
        u1 = 639 - u1;
    if (v1 < 0)
        v1 = -v1;
    else if (v1 >= 240)
        v1 = 479 - v1;
    if (u2 < 0)
        u2 = -u2;
    else if (u2 >= 320)
        u2 = 639 - u2;
    if (v2 < 0)
        v2 = -v2;
    else if (v2 >= 240)
        v2 = 479 - v2;

    int px0 = box_x + (u0 * 3) / 10;
    int py0 = box_y + (v0 * 3) / 10;
    int px1 = box_x + (u1 * 3) / 10;
    int py1 = box_y + (v1 * 3) / 10;
    int px2 = box_x + (u2 * 3) / 10;
    int py2 = box_y + (v2 * 3) / 10;

    draw_line_clipped(full_fb, scr_w, px0 + 1, py0 + 1, px1 + 1, py1 + 1, box_x, box_y, box_x + box_w - 1,
                      box_y + box_h - 1, 0);
    draw_line_clipped(full_fb, scr_w, px0 + 1, py0 + 1, px2 + 1, py2 + 1, box_x, box_y, box_x + box_w - 1,
                      box_y + box_h - 1, 0);
    draw_line_clipped(full_fb, scr_w, px1 + 1, py1 + 1, px2 + 1, py2 + 1, box_x, box_y, box_x + box_w - 1,
                      box_y + box_h - 1, 0);

    draw_line_clipped(full_fb, scr_w, px0, py0, px1, py1, box_x, box_y, box_x + box_w - 1, box_y + box_h - 1, fg_hi);
    draw_line_clipped(full_fb, scr_w, px0, py0, px2, py2, box_x, box_y, box_x + box_w - 1, box_y + box_h - 1, fg_hi);
    draw_line_clipped(full_fb, scr_w, px1, py1, px2, py2, box_x, box_y, box_x + box_w - 1, box_y + box_h - 1, fg_dim);

    for (int oy = -1; oy <= 1; oy++) {
        for (int ox = -1; ox <= 1; ox++) {
            int ax = px0 + ox, ay = py0 + oy;
            if (ax >= box_x && ax < box_x + box_w && ay >= box_y && ay < box_y + box_h) {
                full_fb[ay * scr_w + ax] = (ox == 0 && oy == 0) ? fg_hi : 0;
            }
        }
    }

    /* Update text telemetry every 4th frame to save ~80% of text rendering CPU */
    if ((hud_frame_div++ & 3U) != 0U) return;

    char line[20];
    draw_str_8x8(full_fb, scr_w, 8, 88, "SRC:", fg_dim, 0);
    snprintf(line, sizeof(line), "%-12.12s", st->bead_mode ? "BEADS(56)" : st->src_name);
    draw_str_8x8(full_fb, scr_w, 8, 98, line, fg_hi, 0);

    const char *sym_lbl = (st->sym_mode == 0) ? "6-PT HEX" : (st->sym_mode == 1) ? "8-PT OCT" : "12-PT ICE";
    snprintf(line, sizeof(line), "SYM:%-8s", sym_lbl);
    draw_str_8x8(full_fb, scr_w, 8, 114, line, fg_hi, 0);

    int deg = ((st->angle_384 % 384 + 384) % 384) * 360 / 384;
    snprintf(line, sizeof(line), "ANG:%03d DEG ", deg);
    draw_str_8x8(full_fb, scr_w, 8, 128, line, fg_hi, 0);

    snprintf(line, sizeof(line), "UV:%3d,%3d  ", u0, v0);
    draw_str_8x8(full_fb, scr_w, 8, 142, line, fg_hi, 0);

    int zoom_pct = (int)((6553600L) / (st->zoom_fp > 0 ? st->zoom_fp : 65536L));
    snprintf(line, sizeof(line), "ZOOM:%3d%%   ", zoom_pct);
    draw_str_8x8(full_fb, scr_w, 8, 156, line, fg_hi, 0);

    snprintf(line, sizeof(line), "RUN:%-4s    ", st->auto_spin ? "AUTO" : "HOLD");
    draw_str_8x8(full_fb, scr_w, 8, 170, line, fg_hi, 0);

    draw_str_8x8(full_fb, scr_w, 8, 190, "B:BEAD M:SYM", fg_dim, 0);
    draw_str_8x8(full_fb, scr_w, 8, 200, "N:IMG  I:HUD", fg_dim, 0);
    draw_str_8x8(full_fb, scr_w, 8, 210, "+/-:ZOOM", fg_dim, 0);
    draw_str_8x8(full_fb, scr_w, 8, 220, "SPC:HOLD Q:X", fg_dim, 0);
}
