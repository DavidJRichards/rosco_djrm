#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <machine.h>
#include "xosera_m68k_api.h"

#define SCR_W 320
#define SCR_H 240
#define CENTER_X 160
#define CENTER_Y 120
#define RADIUS 96
#define RADIUS_SQ (RADIUS * RADIUS)
#define SCOPE_X0 (CENTER_X - RADIUS)
#define SCOPE_Y0 (CENTER_Y - RADIUS)
#define SCOPE_W (RADIUS * 2)
#define SCOPE_H (RADIUS * 2)
#define CIRCLE_STEPS 384

typedef struct {
    uint8_t r;
    uint8_t hex_theta;   /* 0..63 (6-point, 60-deg) */
    uint8_t oct_theta;   /* 0..47 (8-point, 45-deg) */
    uint8_t dodec_theta; /* 0..31 (12-point, 30-deg) */
} full_px_t;

static int32_t sin_lut[CIRCLE_STEPS];
static uint8_t tex_buf[SCR_W * SCR_H];
static uint8_t fb_buf[SCR_W * SCR_H];
static full_px_t full_lut[SCOPE_W * SCOPE_H];
static int32_t wedge_cos[64];
static int32_t wedge_sin[64];

static const uint16_t ansi_colors[16] = {0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
                                         0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff};

/* Exact 97-entry quarter-wave sine table (0..90 deg in 384-step circle, 16.16 fixed-point) */
static const int32_t SIN_Q1[97] = {
    0,     1072,  2144,  3216,  4286,  5356,  6424,  7490,  8555,  9616,  10676, 11732, 12785, 13835,
    14881, 15924, 16962, 17996, 19024, 20048, 21066, 22078, 23085, 24085, 25080, 26067, 27048, 28021,
    28987, 29946, 30896, 31838, 32768, 33696, 34612, 35519, 36410, 37298, 38176, 39040, 39898, 40746,
    41582, 42404, 43220, 44024, 44816, 45596, 46341, 47118, 47858, 48586, 49302, 50004, 50692, 51368,
    52030, 52678, 53312, 53932, 54538, 55130, 55706, 56268, 56756, 57348, 57866, 58368, 58854, 59326,
    59782, 60222, 60646, 61054, 61446, 61822, 62182, 62526, 62854, 63166, 63460, 63738, 64000, 64246,
    64474, 64686, 64882, 65060, 65222, 65366, 65494, 65606, 65536, 65536, 65536, 65536, 65536};

static const uint8_t ATAN_OCT[49] = {0,  1,  3,  4,  5,  6,  8,  9,  10, 11, 13, 14, 15, 16, 17, 19, 20,
                                     21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,
                                     37, 38, 39, 40, 41, 42, 42, 43, 44, 45, 45, 46, 47, 47, 48};

static void build_sin_lut(void) {
    for (int i = 0; i < 96; i++) {
        sin_lut[i] = SIN_Q1[i];
        sin_lut[96 + i] = SIN_Q1[96 - i];
        sin_lut[192 + i] = -SIN_Q1[i];
        sin_lut[288 + i] = -SIN_Q1[96 - i];
    }
}

static inline int32_t fp_sin(int angle) {
    int a = angle % CIRCLE_STEPS;
    if (a < 0) a += CIRCLE_STEPS;
    return sin_lut[a];
}

static inline int32_t fp_cos(int angle) {
    return fp_sin(angle + 96);
}

__attribute__((noinline)) static int int_atan2_384(int y, int x) {
    if (x == 0 && y == 0) return 0;

    uint32_t ax = (x < 0) ? (uint32_t)(-x) : (uint32_t)x;
    uint32_t ay = (y < 0) ? (uint32_t)(-y) : (uint32_t)y;

    uint32_t oct;
    if (ax >= ay) {
        uint32_t idx = (ay * 48U + (ax >> 1)) / ax;
        if (idx > 48U) idx = 48U;
        oct = ATAN_OCT[idx];
    } else {
        uint32_t idx = (ax * 48U + (ay >> 1)) / ay;
        if (idx > 48U) idx = 48U;
        oct = 96U - ATAN_OCT[idx]; /* 90 deg (96 steps) minus angle from Y-axis */
    }

    int ang;
    if (x >= 0) {
        ang = (y >= 0) ? (int)oct : (384 - (int)oct);
    } else {
        ang = (y >= 0) ? (192 - (int)oct) : (192 + (int)oct);
    }

    if (ang < 0) ang += CIRCLE_STEPS;
    if (ang >= CIRCLE_STEPS) ang -= CIRCLE_STEPS;
    return ang;
}

static uint8_t int_sqrt(int n) {
    if (n <= 0) return 0;
    int x = n;
    int y = (x + 1) >> 1;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return (uint8_t)x;
}

__attribute__((noinline)) static void build_polar_lut(void) {
    for (int py = 0; py < SCOPE_H; py++) {
        int dy = py - RADIUS;
        for (int px = 0; px < SCOPE_W; px++) {
            int dx = px - RADIUS;
            int r2 = dx * dx + dy * dy;
            full_px_t *p = &full_lut[py * SCOPE_W + px];

            if (r2 > RADIUS_SQ) {
                p->r = 255;
                p->hex_theta = 0;
                p->oct_theta = 0;
                p->dodec_theta = 0;
            } else {
                p->r = int_sqrt(r2);
                int theta = int_atan2_384(dy, dx);

                int hex_sec = theta >> 6;
                int hex_loc = theta & 63;
                p->hex_theta = (uint8_t)((hex_sec & 1) ? (63 - hex_loc) : hex_loc);

                int oct_sec = theta / 48;
                int oct_loc = theta % 48;
                p->oct_theta = (uint8_t)((oct_sec & 1) ? (47 - oct_loc) : oct_loc);

                int dod_sec = theta >> 5;
                int dod_loc = theta & 31;
                p->dodec_theta = (uint8_t)((dod_sec & 1) ? (31 - dod_loc) : dod_loc);
            }
        }
    }
}

/* Build an asymmetrical test texture:
 * - Strong horizontal gradient (u) + vertical gradient (v)
 * - Bright white stripe (index 255) ONLY along v = 120..124, u >= 160
 * - Bright gold spot (index 253) ONLY at (u = 200, v = 140)
 */
static void build_test_texture(void) {
    for (int y = 0; y < SCR_H; y++) {
        for (int x = 0; x < SCR_W; x++) {
            uint8_t c = (uint8_t)(1 + ((x >> 3) & 31) + (((y >> 3) & 7) << 5));
            if (x >= 160 && y >= 119 && y <= 122) {
                c = 255; /* Bright white ray along +U axis from center (160,120) */
            } else if ((x - 200) * (x - 200) + (y - 145) * (y - 145) < 64) {
                c = 253; /* Gold dot off-axis inside first wedge */
            }
            tex_buf[y * SCR_W + x] = c;
        }
    }
}

static void run_serial_diagnostics(void) {
    char buf[96];
    mcPrintln("=== KALEIDOSCOPE MATH DIAGNOSTIC ===");

    int test_angles[] = {0, 32, 64, 96, 128, 192, 288};
    for (int i = 0; i < 7; i++) {
        int a = test_angles[i];
        snprintf(buf, sizeof(buf), "step %3d (%3d deg): sin=%7ld  cos=%7ld", a, (a * 360) / 384, (long)fp_sin(a),
                 (long)fp_cos(a));
        mcPrintln(buf);
    }

    mcPrintln("--- 12 Clock Directions (dy, dx) -> theta (0..383) & hex_theta (0..63) ---");
    for (int k = 0; k < 12; k++) {
        int a = k * 32; /* Every 30 degrees */
        int dx = (int)((fp_cos(a) * 50) >> 16);
        int dy = (int)((fp_sin(a) * 50) >> 16);
        int th = int_atan2_384(dy, dx);
        int hs = th >> 6;
        int hl = th & 63;
        int ht = (hs & 1) ? (63 - hl) : hl;
        snprintf(buf, sizeof(buf), "k=%2d (%3d deg) dx=%3d dy=%3d -> theta=%3d  hex_sec=%d hex_theta=%2d", k, k * 30,
                 dx, dy, th, hs, ht);
        mcPrintln(buf);
    }
}

static void init_gfx_8bpp(uint16_t *orig_w, uint16_t *orig_tc) {
    xv_prep();
    *orig_w = xosera_vid_width();
    *orig_tc = xreg_getw(PA_TILE_CTRL);
    if (xosera_vid_width() != 640) xosera_init(XINIT_CONFIG_640x480);

    xwait_not_vblank();
    xwait_vblank();
    xreg_setw(PA_GFX_CTRL, 0x0080);
    xreg_setw(PB_GFX_CTRL, 0x0080);
    xreg_setw(VID_CTRL, 0x0000);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, 640);

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    xmem_setw_next(0x0000);
    for (int i = 1; i < 253; i++) {
        uint16_t r = (uint16_t)((i & 31) >> 1);
        uint16_t g = (uint16_t)(((i >> 5) & 7) << 1);
        uint16_t b = (uint16_t)(15 - (r >> 1));
        xmem_setw_next((uint16_t)((r << 8) | (g << 4) | b));
    }
    xmem_setw_next(0x0FF0); /* 253 = Gold */
    xmem_setw_next(0x00FF); /* 254 = Cyan */
    xmem_setw_next(0x0FFF); /* 255 = Pure White */

    xm_setbl(SYS_CTRL, 0x0F);
    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);
    for (uint32_t i = 0; i < (SCR_W * SCR_H) / 2; i++)
        xm_setw(DATA, 0x0000);
    memset(fb_buf, 0, sizeof(fb_buf));

    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, SCR_W / 2);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);
    xwait_vblank();
    xreg_setw(PA_GFX_CTRL, 0x0065);
}

static void restore_console(uint16_t orig_w, uint16_t orig_tc) {
    xv_prep();
    xm_setbh(SYS_CTRL, 0x07);
    xreg_setw(COPP_CTRL, 0x0000);
    xm_setbl(INT_CTRL, INT_CTRL_CLEAR_ALL_F);
    if (xosera_vid_width() != orig_w) {
        xosera_init((orig_w == 848) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480);
    }
    xwait_not_vblank();
    xwait_vblank();
    xreg_setw(VID_CTRL, 0x0008);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, xosera_vid_width());
    xreg_setw(PA_GFX_CTRL, 0x0000);
    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, xosera_vid_width() / 8);
    xreg_setw(PB_GFX_CTRL, 0x0080);
    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++)
        xmem_setw_next(ansi_colors[i]);
    while (mcCheckchar())
        mcReadchar();
    printf("\033c");
    if ((orig_tc & 0x000F) == 0x0007) printf("\033)\033[2J\033[H");
}

static void render_frame(int angle, uint8_t sym_mode) {
    int wedge_steps = (sym_mode == 0) ? 64 : (sym_mode == 1) ? 48 : 32;
    for (int t = 0; t < wedge_steps; t++) {
        wedge_cos[t] = fp_cos(angle + t);
        wedge_sin[t] = fp_sin(angle + t);
    }

    uint8_t rim_col = (sym_mode == 0) ? 255 : (sym_mode == 1) ? 254 : 253;
    const full_px_t *p = full_lut;

    for (int py = 0; py < SCOPE_H; py++) {
        uint8_t *dst = &fb_buf[(SCOPE_Y0 + py) * SCR_W + SCOPE_X0];
        for (int px = 0; px < SCOPE_W; px++, p++) {
            uint8_t r = p->r;
            if (r == 255) {
                dst++;
                continue;
            }
            if (r >= RADIUS - 2) {
                *dst++ = rim_col;
                continue;
            }

            uint8_t t = (sym_mode == 0) ? p->hex_theta : (sym_mode == 1) ? p->oct_theta : p->dodec_theta;

            /* Sample centered at (160, 120) so (tu, tv) never hits 0 boundary */
            int tu = 160 + (int)((r * wedge_cos[t]) >> 16);
            int tv = 120 + (int)((r * wedge_sin[t]) >> 16);
            if (tu < 0)
                tu = 0;
            else if (tu >= SCR_W)
                tu = SCR_W - 1;
            if (tv < 0)
                tv = 0;
            else if (tv >= SCR_H)
                tv = SCR_H - 1;

            *dst++ = tex_buf[tv * SCR_W + tu];
        }
    }

    xv_prep();
    xwait_not_vblank();
    xwait_vblank();
    xm_setw(WR_INCR, 0x0001);
    for (int py = SCOPE_Y0; py < SCOPE_Y0 + SCOPE_H; py++) {
        xm_setw(WR_ADDR, (uint16_t)(py * (SCR_W / 2) + (SCOPE_X0 / 2)));
        const uint16_t *wptr = (const uint16_t *)(const void *)&fb_buf[py * SCR_W + SCOPE_X0];
        for (uint16_t i = 0; i < SCOPE_W / 2; i++)
            xm_setw(DATA, *wptr++);
    }
}

int kmain(void) {
    build_sin_lut();
    build_polar_lut();
    build_test_texture();
    run_serial_diagnostics();

    uint16_t orig_w = 0, orig_tc = 0;
    init_gfx_8bpp(&orig_w, &orig_tc);

    int angle = 0;
    uint8_t sym_mode = 0;
    bool spin = false;

    while (true) {
        if (spin) angle = (angle + 1) % CIRCLE_STEPS;

        while (mcCheckchar()) {
            char c = (char)mcReadchar();
            if (c == 'q' || c == 'Q') {
                restore_console(orig_w, orig_tc);
                return 0;
            }
            if (c == '1') sym_mode = 0;
            if (c == '2') sym_mode = 1;
            if (c == '3') sym_mode = 2;
            if (c == ' ') spin = !spin;
        }

        render_frame(angle, sym_mode);
    }
}
