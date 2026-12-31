#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <sdfat.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include "ikbd_mouse.h"
#include "kaleido_beads.h"
#include "kaleido_hud.h"

#define SCR_W 320
#define SCR_H 240
#define CENTER_X 216
#define CENTER_Y 120
#define RADIUS 96
#define RADIUS_SQ (RADIUS * RADIUS)

#define SCOPE_X0 (CENTER_X - RADIUS) /* 120 */
#define SCOPE_Y0 (CENTER_Y - RADIUS) /* 24 */
#define SCOPE_W (RADIUS * 2)         /* 192 */
#define SCOPE_H (RADIUS * 2)         /* 192 */

#define MAX_XRA_FILES 32
#define CIRCLE_STEPS 384

/* Canonical 60-deg wedge pixels (~4,850 entries in cached lower 1 MB) */
typedef struct {
    uint16_t flat_idx; /* theta * RADIUS + r */
    uint8_t theta;
    uint8_t is_rim;
} canon_px_t;

/* All hot buffers kept inside cached lower 1 MB RAM (0x00080000 .. 0x000EAFFF) */
static uint8_t *const tex_buf = (uint8_t *)0x00080000UL;                   /* 76,800 B (320x240) */
static uint8_t *const full_fb = (uint8_t *)0x00093000UL;                   /* 76,800 B (320x240) */
static canon_px_t *const canon_lut = (canon_px_t *)0x000A6000UL;           /* 20,800 B (5,200 x 4) */
static uint8_t *const canon_col = (uint8_t *)0x000AC000UL;                 /*  5,200 B color cache */
static int16_t (*const rad_u)[RADIUS] = (int16_t (*)[RADIUS])0x000AE000UL; /* 12,288 B */
static int16_t (*const rad_v)[RADIUS] = (int16_t (*)[RADIUS])0x000B1000UL; /* 12,288 B */
static uint16_t (*const dest_map)[SCOPE_W * SCOPE_H] =
    (uint16_t (*)[SCOPE_W * SCOPE_H])0x000B4000UL; /* 221,184 B (3 modes x 192x192 x 2 B) */

static int num_canon = 0;

typedef struct {
    char magic[4];   /* "XRAW" */
    uint16_t width;  /* 320 or 424 */
    uint16_t height; /* 240 */
    uint8_t reserved[8];
} xraw_header_t;

static const uint16_t ansi_colors[16] = {0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
                                         0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff};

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

static int32_t sin_lut[CIRCLE_STEPS];
static uint16_t wrap_u[SCR_W * 4];
static uint32_t wrap_v_row[SCR_H * 4];

static uint16_t pal_buf[256];
static uint8_t row_tmp[424];

static char xra_files[MAX_XRA_FILES][32];
static int num_xra_files = 0;
static int cur_xra_idx = 0;
static bool sd_ready = false;

static void build_tables(void) {
    for (int i = 0; i < 96; i++) {
        sin_lut[i] = SIN_Q1[i];
        sin_lut[96 + i] = SIN_Q1[96 - i];
        sin_lut[192 + i] = -SIN_Q1[i];
        sin_lut[288 + i] = -SIN_Q1[96 - i];
    }

    for (int i = 0; i < SCR_W * 4; i++) {
        int u = (i - SCR_W) % (SCR_W * 2);
        if (u < 0) u += SCR_W * 2;
        if (u >= SCR_W) u = (SCR_W * 2 - 1) - u;
        wrap_u[i] = (uint16_t)u;
    }
    for (int i = 0; i < SCR_H * 4; i++) {
        int v = (i - SCR_H) % (SCR_H * 2);
        if (v < 0) v += SCR_H * 2;
        if (v >= SCR_H) v = (SCR_H * 2 - 1) - v;
        wrap_v_row[i] = (uint32_t)v * SCR_W;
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
        oct = 96U - ATAN_OCT[idx];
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
    static uint16_t grid_idx[SCOPE_H][SCOPE_W];
    memset(grid_idx, 0xFF, sizeof(grid_idx));
    num_canon = 0;

    for (int py = 0; py < SCOPE_H; py++) {
        int dy = py - RADIUS;
        for (int px = 0; px < SCOPE_W; px++) {
            int dx = px - RADIUS;
            int r2 = dx * dx + dy * dy;
            if (r2 > RADIUS_SQ) continue;

            int theta = int_atan2_384(dy, dx);
            if (theta < 64 && num_canon < 5199) {
                uint8_t r = int_sqrt(r2);
                canon_px_t *c = &canon_lut[num_canon];
                c->flat_idx = (uint16_t)((uint16_t)theta * RADIUS + r);
                c->theta = (uint8_t)theta;
                c->is_rim = (uint8_t)(r >= RADIUS - 2);
                grid_idx[py][px] = (uint16_t)num_canon;
                num_canon++;
            }
        }
    }

    static const int wedge_sz[3] = {64, 48, 32};

    for (int mode = 0; mode < 3; mode++) {
        int wsz = wedge_sz[mode];
        for (int py = 0; py < SCOPE_H; py++) {
            int dy = py - RADIUS;
            for (int px = 0; px < SCOPE_W; px++) {
                int dx = px - RADIUS;
                int r2 = dx * dx + dy * dy;
                uint32_t out_i = (uint32_t)py * SCOPE_W + px;

                if (r2 > RADIUS_SQ) {
                    dest_map[mode][out_i] = 5199U;
                    continue;
                }

                int theta = int_atan2_384(dy, dx);
                int sec = theta / wsz;
                int loc = theta % wsz;
                int fold = (sec & 1) ? ((wsz - 1) - loc) : loc;

                uint8_t r = int_sqrt(r2);
                int sx = RADIUS + (int)((r * fp_cos(fold) + 32768L) >> 16);
                int sy = RADIUS + (int)((r * fp_sin(fold) + 32768L) >> 16);
                if (sx < 0)
                    sx = 0;
                else if (sx >= SCOPE_W)
                    sx = SCOPE_W - 1;
                if (sy < 0)
                    sy = 0;
                else if (sy >= SCOPE_H)
                    sy = SCOPE_H - 1;

                uint16_t idx = grid_idx[sy][sx];
                if (idx == 0xFFFFU) {
                    for (int oy = -1; oy <= 1 && idx == 0xFFFFU; oy++) {
                        for (int ox = -1; ox <= 1; ox++) {
                            int ny = sy + oy, nx = sx + ox;
                            if (ny >= 0 && ny < SCOPE_H && nx >= 0 && nx < SCOPE_W) {
                                idx = grid_idx[ny][nx];
                                if (idx != 0xFFFFU) break;
                            }
                        }
                    }
                }
                dest_map[mode][out_i] = (idx != 0xFFFFU) ? idx : 5199U;
            }
        }
    }
}

static void generate_fallback_stained_glass(void) {
    pal_buf[0] = 0x0000;
    for (int i = 1; i < 256; i++) {
        int sector = (i - 1) >> 6;
        int shade = ((i - 1) & 63) >> 2;
        uint16_t r = 0, g = 0, b = 0;
        switch (sector) {
        case 0:
            r = shade >> 2;
            g = shade >> 1;
            b = shade;
            break;
        case 1:
            r = shade;
            g = (shade * 3) >> 2;
            b = 1;
            break;
        case 2:
            r = shade;
            g = shade >> 2;
            b = shade >> 1;
            break;
        default:
            r = shade >> 2;
            g = shade;
            b = shade >> 1;
            break;
        }
        pal_buf[i] = (uint16_t)(((r & 0xFU) << 8) | ((g & 0xFU) << 4) | (b & 0xFU));
    }
    pal_buf[253] = 0x0FF0; /* Gold accent for HUD */
    pal_buf[254] = 0x00FF; /* Cyan accent */
    pal_buf[255] = 0x0FFF; /* Pure White for HUD text & rim */

    for (int y = 0; y < SCR_H; y++) {
        for (int x = 0; x < SCR_W; x++) {
            int u = (x * 7 + y * 3) ^ ((x >> 3) * 19);
            int v = (y * 7 - x * 3) ^ ((y >> 3) * 23);
            int wx = x + (v & 15);
            int wy = y + (u & 15);
            int cell_x = wx & 31;
            int cell_y = wy & 31;
            if (cell_x < 2 || cell_y < 2) {
                tex_buf[y * SCR_W + x] = 0;
            } else {
                int sector = ((wx >> 5) + (wy >> 5) * 3) & 3;
                int dx = cell_x - 16;
                int dy = cell_y - 16;
                int shade = 63 - ((dx * dx + dy * dy) >> 3);
                if (shade < 8) shade = 8;
                if (shade > 63) shade = 63;
                tex_buf[y * SCR_W + x] = (uint8_t)(1 + (sector << 6) + shade);
            }
        }
    }
}

static bool has_xra_ext(const char *name) {
    size_t len = strlen(name);
    if (len < 5) return false;
    return (name[len - 4] == '.' && toupper((unsigned char)name[len - 3]) == 'X' &&
            toupper((unsigned char)name[len - 2]) == 'R' && toupper((unsigned char)name[len - 1]) == 'A');
}

static bool str_eq_nocase(const char *a, const char *b) {
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

__attribute__((noinline)) static void scan_sd_xra_files(void) {
    num_xra_files = 0;
    if (!SD_check_support() || !SD_FAT_initialize()) {
        sd_ready = false;
        return;
    }
    sd_ready = true;

    uint32_t sd_scratch[256];
    memset(sd_scratch, 0, sizeof(sd_scratch));

    FL_DIR *dirstat = (FL_DIR *)&sd_scratch[0];
    struct fs_dir_ent *dirent = (struct fs_dir_ent *)&sd_scratch[32];

    if (fl_opendir("/", dirstat)) {
        while (fl_readdir(dirstat, dirent) == 0 && num_xra_files < MAX_XRA_FILES) {
            if (!dirent->is_dir && has_xra_ext(dirent->filename)) {
                snprintf(xra_files[num_xra_files], sizeof(xra_files[0]), "/%s", dirent->filename);
                num_xra_files++;
            }
        }
        fl_closedir(dirstat);
    }

    for (int i = 1; i < num_xra_files; i++) {
        if (str_eq_nocase(xra_files[i], "/FLAMM.XRA")) {
            char tmp[32];
            memcpy(tmp, xra_files[0], sizeof(tmp));
            memcpy(xra_files[0], xra_files[i], sizeof(tmp));
            memcpy(xra_files[i], tmp, sizeof(tmp));
            break;
        }
    }
}

static bool load_xra_texture(const char *path) {
    if (!sd_ready) return false;
    FILE *f = fl_fopen(path, "rb");
    if (!f) return false;

    xraw_header_t hdr;
    if (fl_fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || hdr.magic[0] != 'X' || hdr.magic[1] != 'R' ||
        hdr.magic[2] != 'A' || hdr.magic[3] != 'W') {
        fl_fclose(f);
        return false;
    }

    if ((hdr.width != 320 && hdr.width != 424) || hdr.height != 240) {
        fl_fclose(f);
        return false;
    }

    if (fl_fread(pal_buf, 1, 512, f) != 512) {
        fl_fclose(f);
        return false;
    }
    pal_buf[0] = 0x0000;
    pal_buf[253] = 0x0FF0; /* Keep HUD gold & white crisp on any .XRA palette */
    pal_buf[254] = 0x00FF;
    pal_buf[255] = 0x0FFF;

    if (hdr.width == 320) {
        size_t got = fl_fread(tex_buf, 1, SCR_W * SCR_H, f);
        fl_fclose(f);
        return (got == SCR_W * SCR_H);
    } else {
        int x_skip = (424 - SCR_W) / 2;
        for (int y = 0; y < SCR_H; y++) {
            if (fl_fread(row_tmp, 1, 424, f) != 424) {
                fl_fclose(f);
                return false;
            }
            memcpy(&tex_buf[y * SCR_W], &row_tmp[x_skip], SCR_W);
        }
        fl_fclose(f);
        return true;
    }
}

static void upload_palette(void) {
    xv_prep();
    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 256; i++) {
        xmem_setw_next(pal_buf[i]);
    }
}

static void init_xosera_320x240_8bpp(uint16_t *orig_width, uint16_t *orig_tile_ctrl) {
    xv_prep();
    *orig_width = xosera_vid_width();
    *orig_tile_ctrl = xreg_getw(PA_TILE_CTRL);

    if (xosera_vid_width() != 640) {
        xosera_init(XINIT_CONFIG_640x480);
    }

    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(PA_GFX_CTRL, 0x0080);
    xreg_setw(PB_GFX_CTRL, 0x0080);
    xreg_setw(VID_CTRL, 0x0000);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, xosera_vid_width());

    upload_palette();

    xm_setbl(SYS_CTRL, 0x0F);
    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);
    for (uint32_t i = 0; i < (SCR_W * SCR_H) / 2; i++) {
        xm_setw(DATA, 0x0000);
    }
    memset(full_fb, 0, SCR_W * SCR_H);

    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, SCR_W / 2);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    xwait_vblank();
    xreg_setw(PA_GFX_CTRL, 0x0065);
}

static void restore_text_console(uint16_t orig_width, uint16_t orig_tile_ctrl) {
    xv_prep();

    xm_setbh(SYS_CTRL, 0x07);
    xreg_setw(COPP_CTRL, 0x0000);
    xm_setbl(INT_CTRL, INT_CTRL_CLEAR_ALL_F);

    if (xosera_vid_width() != orig_width) {
        uint8_t orig_cfg = (orig_width == 848) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
        xosera_init(orig_cfg);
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
    printf("\033c");
    if ((orig_tile_ctrl & 0x000F) == 0x0007) {
        printf("\033)\033[2J\033[H");
    }
}

static void render_kaleidoscope(int u_center, int v_center, int angle, int32_t zoom_fp, uint8_t sym_mode) {
    uint8_t max_theta = (sym_mode == 0) ? 64 : (sym_mode == 1) ? 48 : 32;

    for (int t = 0; t < max_theta; t++) {
        int32_t du = (fp_cos(angle + t) * zoom_fp) >> 16;
        int32_t dv = (fp_sin(angle + t) * zoom_fp) >> 16;
        int32_t acc_u = 0, acc_v = 0;
        for (int r = 0; r < RADIUS; r++) {
            rad_u[t][r] = (int16_t)(acc_u >> 16);
            rad_v[t][r] = (int16_t)(acc_v >> 16);
            acc_u += du;
            acc_v += dv;
        }
    }

    int u0 = u_center % (SCR_W * 2);
    if (u0 < 0) u0 += SCR_W * 2;
    u0 += SCR_W * 2; /* Even multiple of 2*SCR_W preserves exact non-mirrored orientation */

    int v0 = v_center % (SCR_H * 2);
    if (v0 < 0) v0 += SCR_H * 2;
    v0 += SCR_H * 2; /* Even multiple of 2*SCR_H preserves exact non-mirrored orientation */

    uint8_t rim_col = (sym_mode == 0) ? 255 : (sym_mode == 1) ? 254 : 253;

    /* Pass 1: Compute ONLY the active canonical wedge pixels */
    const int16_t *rad_u_flat = (const int16_t *)rad_u;
    const int16_t *rad_v_flat = (const int16_t *)rad_v;
    const canon_px_t *c = canon_lut;
    for (int i = 0; i < num_canon; i++, c++) {
        if (c->theta >= max_theta) continue;
        if (c->is_rim) {
            canon_col[i] = rim_col;
        } else {
            uint16_t f = c->flat_idx;
            uint16_t tu = wrap_u[u0 + rad_u_flat[f]];
            uint32_t tv_off = wrap_v_row[v0 + rad_v_flat[f]];
            canon_col[i] = tex_buf[tv_off + tu];
        }
    }

    /* Pass 2: 16-pixel-unrolled 68030 assembly scatter (192x192 = 2,304 x 16 px) */
    canon_col[5199] = 0;
    const uint8_t *cc = canon_col;
    const uint16_t *m = dest_map[sym_mode];
    for (int py = 0; py < SCOPE_H; py++) {
        uint8_t *dst = &full_fb[(SCOPE_Y0 + py) * SCR_W + SCOPE_X0];
        uint16_t blocks = SCOPE_W / 16; /* 12 blocks x 16 px = 192 px */
        __asm__ volatile("1:\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "move.w (%0)+, %%d0\n\t"
                         "move.b (%3, %%d0.w), (%1)+\n\t"
                         "subq.w #1, %2\n\t"
                         "bne.s  1b\n\t"
                         : "+a"(m), "+a"(dst), "+d"(blocks)
                         : "a"(cc)
                         : "d0", "memory", "cc");
    }
}

static void present_frame(bool show_hud) {
    xv_prep();
    xm_setw(WR_INCR, 0x0001);

    if (show_hud) {
        /* Blit x = 0..311 (78 longs = 312 pixels per row) across all 240 rows */
        const uint16_t longs_per_row = 312 / 4;
        for (int py = 0; py < SCR_H; py++) {
            uint16_t vram_addr = (uint16_t)(py * (SCR_W / 2));
            xm_setw(WR_ADDR, vram_addr);
            const uint32_t *lptr = (const uint32_t *)(const void *)&full_fb[py * SCR_W];
            for (uint16_t i = 0; i < longs_per_row; i++) {
                uint32_t v = *lptr++;
                __asm__ volatile("movep.l %0, 0x28(%1)" : : "d"(v), "a"(xosera_ptr));
            }
        }
    } else {
        /* Blit only the 192x192 circular scope at x = 120..311 */
        const uint16_t longs_per_row = SCOPE_W / 4;
        for (int py = 0; py < SCOPE_H; py++) {
            uint16_t vram_addr = (uint16_t)((SCOPE_Y0 + py) * (SCR_W / 2) + (SCOPE_X0 / 2));
            xm_setw(WR_ADDR, vram_addr);
            const uint32_t *lptr = (const uint32_t *)(const void *)&full_fb[(SCOPE_Y0 + py) * SCR_W + SCOPE_X0];
            for (uint16_t i = 0; i < longs_per_row; i++) {
                uint32_t v = *lptr++;
                __asm__ volatile("movep.l %0, 0x28(%1)" : : "d"(v), "a"(xosera_ptr));
            }
        }
    }
}

static void clear_left_panel_vram(void) {
    xv_prep();
    xwait_vblank();
    xm_setw(WR_INCR, 0x0001);
    for (int py = 0; py < SCR_H; py++) {
        xm_setw(WR_ADDR, (uint16_t)(py * (SCR_W / 2)));
        for (int i = 0; i < 60; i++) {
            xm_setw(DATA, 0x0000);
        }
    }
}

int kmain(void) {
    build_tables();
    build_polar_lut();
    generate_fallback_stained_glass();
    beads_init();
    hud_init();
    scan_sd_xra_files();
    if (num_xra_files > 0) {
        (void)load_xra_texture(xra_files[0]);
    }

    mouse_t mouse;
    bool has_mouse = mouse_init(&mouse, SCR_W, SCR_H);

    uint16_t orig_width = 0, orig_tile_ctrl = 0;
    init_xosera_320x240_8bpp(&orig_width, &orig_tile_ctrl);

    int angle_fp = 0;
    int u_fp = 160 << 8;
    int v_fp = 120 << 8;
    int32_t zoom_fp = 0x00010000L;
    bool auto_spin = true;
    uint8_t sym_mode = 0;
    bool bead_mode = false;
    bool show_hud = true;

    int prev_mx = mouse.x;
    int prev_my = mouse.y;

    mouse_set_pos(&mouse, SCR_W / 2, SCR_H / 2);
    prev_mx = SCR_W / 2;
    prev_my = SCR_H / 2;
    while (true) {
        int last_dx = 0;
        int last_dy = 0;

        if (has_mouse) {
            mouse_update(&mouse);
            int dx = mouse.x - prev_mx;
            int dy = mouse.y - prev_my;

            if (dx != 0 || dy != 0) {
                last_dx = dx;
                last_dy = dy;
                angle_fp += dx * 64;
                u_fp += dx << 8;
                v_fp += dy << 8;
                mouse_set_pos(&mouse, SCR_W / 2, SCR_H / 2);
                prev_mx = SCR_W / 2;
                prev_my = SCR_H / 2;
            }

            if (mouse_pressed(&mouse, MOUSE_BTN_LEFT)) {
                if (bead_mode) {
                    beads_init(); /* Left-click in Bead Mode gives a fresh shake */
                } else if (num_xra_files > 1) {
                    cur_xra_idx = (cur_xra_idx + 1) % num_xra_files;
                    if (load_xra_texture(xra_files[cur_xra_idx])) {
                        upload_palette();
                    }
                } else {
                    auto_spin = !auto_spin;
                }
            }

            if (mouse_pressed(&mouse, MOUSE_BTN_RIGHT)) {
                auto_spin = !auto_spin;
            }
        }

        if (auto_spin) {
            angle_fp += 256;
            u_fp += 192;
            v_fp += 128;
        }

        while (mcCheckchar()) {
            unsigned char c = (unsigned char)mcReadchar();

            /* Decode ANSI/VT100 arrow escape sequences: ESC [ A/B/C/D or ESC O A/B/C/D */
            if (c == 0x1B) {
                if (mcCheckchar()) {
                    unsigned char c2 = (unsigned char)mcReadchar();
                    if ((c2 == '[' || c2 == 'O') && mcCheckchar()) {
                        unsigned char c3 = (unsigned char)mcReadchar();
                        const int step = 4 << 8; /* 4 pixels per keypress */
                        if (c3 == 'A') {
                            v_fp -= step;
                            last_dy -= 6;
                            continue;
                        } /* Up */
                        if (c3 == 'B') {
                            v_fp += step;
                            last_dy += 6;
                            continue;
                        } /* Down */
                        if (c3 == 'C') {
                            u_fp += step;
                            last_dx += 6;
                            continue;
                        } /* Right */
                        if (c3 == 'D') {
                            u_fp -= step;
                            last_dx -= 6;
                            continue;
                        } /* Left */
                    }
                }
                continue;
            }

            /* WASD cursor pan (4 px/step) + [ / ] manual angle rotation */
            if (c == 'w' || c == 'W') {
                v_fp -= (4 << 8);
                last_dy -= 6;
                continue;
            }
            if (c == 's' || c == 'S') {
                v_fp += (4 << 8);
                last_dy += 6;
                continue;
            }
            if (c == 'd' || c == 'D') {
                u_fp += (4 << 8);
                last_dx += 6;
                continue;
            }
            if (c == 'a' || c == 'A') {
                u_fp -= (4 << 8);
                last_dx -= 6;
                continue;
            }
            if (c == '[' || c == ',') {
                angle_fp -= (4 << 8);
                continue;
            }
            if (c == ']' || c == '.') {
                angle_fp += (4 << 8);
                continue;
            }

            if (c == 'q' || c == 'Q') {
                restore_text_console(orig_width, orig_tile_ctrl);
                return 0;
            }
            if (c == ' ') {
                auto_spin = !auto_spin;
            }
            if (c == 'i' || c == 'I') {
                show_hud = !show_hud;
                if (!show_hud) {
                    clear_left_panel_vram();
                }
            }
            if (c == 'b' || c == 'B') {
                bead_mode = !bead_mode;
                if (bead_mode) {
                    memset(tex_buf, 0, SCR_W * SCR_H);
                    beads_upload_palette();
                } else if (num_xra_files > 0 && load_xra_texture(xra_files[cur_xra_idx])) {
                    upload_palette();
                } else {
                    generate_fallback_stained_glass();
                    upload_palette();
                }
            }
            if (c == 'm' || c == 'M') {
                sym_mode = (uint8_t)((sym_mode + 1U) % 3U);
            }
            if (c == '+' || c == '=') {
                if (zoom_fp > 0x00006000L) zoom_fp -= 0x00001000L;
            }
            if (c == '-' || c == '_') {
                if (zoom_fp < 0x00020000L) zoom_fp += 0x00001000L;
            }
            if ((c == 'n' || c == 'N') && !bead_mode && num_xra_files > 0) {
                cur_xra_idx = (cur_xra_idx + 1) % num_xra_files;
                if (load_xra_texture(xra_files[cur_xra_idx])) {
                    upload_palette();
                }
            }
        }

        int cur_u = bead_mode ? 160 : (u_fp >> 8);
        int cur_v = bead_mode ? 120 : (v_fp >> 8);
        int cur_a = angle_fp >> 8;

        if (bead_mode) {
            if (auto_spin || last_dx != 0 || last_dy != 0) {
                beads_step(cur_a % CIRCLE_STEPS, last_dx, last_dy);
                beads_render_to_tex(tex_buf, SCR_W, SCR_H);
            }
            render_kaleidoscope(160, 120, cur_a, zoom_fp, sym_mode);
        } else {
            render_kaleidoscope(cur_u, cur_v, cur_a, zoom_fp, sym_mode);
        }

        if (show_hud) {
            const char *sname = "STAINED";
            if (!bead_mode && num_xra_files > 0) {
                sname = xra_files[cur_xra_idx];
                if (sname[0] == '/') sname++;
            }
            kaleido_hud_state_t hst = {.show_hud = show_hud,
                                       .bead_mode = bead_mode,
                                       .sym_mode = sym_mode,
                                       .auto_spin = auto_spin,
                                       .angle_384 = cur_a,
                                       .u_center = cur_u,
                                       .v_center = cur_v,
                                       .zoom_fp = zoom_fp,
                                       .src_name = sname};
            hud_render(full_fb, tex_buf, SCR_W, SCR_H, &hst);
        }

        present_frame(show_hud);
    }

    restore_text_console(orig_width, orig_tile_ctrl);
    return 0;
}
