#include "kaleido_beads.h"
#include <string.h>
#include "xosera_m68k_api.h"

#define NUM_BEADS 64
#define CHAMBER_R 84
#define SPRITE_R 10
#define SPRITE_DIM (SPRITE_R * 2 + 1) /* 21x21 */

typedef struct {
    int32_t x, y;   /* 16.16 fixed-point relative to chamber center (0, 0) */
    int32_t vx, vy; /* 16.16 fixed-point velocity */
    uint8_t hue;    /* 0..5 jewel color family */
    uint8_t shape;  /* 0 = round bead, 1 = diamond shard, 2 = triangle shard */
    uint8_t pad[2];
} bead_t;

static bead_t beads[NUM_BEADS];
static uint8_t bead_sprites[6][3][SPRITE_DIM][SPRITE_DIM]; /* 6 hues x 3 shapes */
static bool sprites_built = false;
static uint32_t rng_state = 0x5A17C0DEUL;

static const int32_t BEAD_SIN_Q1[97] = {
    0,     1072,  2144,  3216,  4286,  5356,  6424,  7490,  8555,  9616,  10676, 11732, 12785, 13835,
    14881, 15924, 16962, 17996, 19024, 20048, 21066, 22078, 23085, 24085, 25080, 26067, 27048, 28021,
    28987, 29946, 30896, 31838, 32768, 33696, 34612, 35519, 36410, 37298, 38176, 39040, 39898, 40746,
    41582, 42404, 43220, 44024, 44816, 45596, 46341, 47118, 47858, 48586, 49302, 50004, 50692, 51368,
    52030, 52678, 53312, 53932, 54538, 55130, 55706, 56268, 56756, 57348, 57866, 58368, 58854, 59326,
    59782, 60222, 60646, 61054, 61446, 61822, 62182, 62526, 62854, 63166, 63460, 63738, 64000, 64246,
    64474, 64686, 64882, 65060, 65222, 65366, 65494, 65606, 65536, 65536, 65536, 65536, 65536};

static int32_t bead_sin(int a) {
    a %= 384;
    if (a < 0) a += 384;
    if (a < 96) return BEAD_SIN_Q1[a];
    if (a < 192) return BEAD_SIN_Q1[192 - a];
    if (a < 288) return -BEAD_SIN_Q1[a - 192];
    return -BEAD_SIN_Q1[384 - a];
}

static int32_t bead_cos(int a) {
    return bead_sin(a + 96);
}

static uint32_t next_rand(void) {
    rng_state = rng_state * 1664525UL + 1013904223UL;
    return rng_state;
}

static void build_bead_sprites(void) {
    if (sprites_built) return;
    const int r = SPRITE_R;
    const int r2 = r * r;
    const int inner_r2 = (r - 1) * (r - 1);
    const int inv_r2 = (16 * 256) / r2;
    const int spec_lim = -(r / 3);

    memset(bead_sprites, 0, sizeof(bead_sprites));
    for (int hue = 0; hue < 6; hue++) {
        uint8_t base_col = (uint8_t)(1 + (hue << 5));
        for (int shape = 0; shape < 3; shape++) {
            for (int dy = -r; dy <= r; dy++) {
                for (int dx = -r; dx <= r; dx++) {
                    int metric;
                    if (shape == 0) {
                        metric = dx * dx + dy * dy;
                    } else if (shape == 1) {
                        int adx = (dx < 0) ? -dx : dx;
                        int ady = (dy < 0) ? -dy : dy;
                        metric = (adx + ady) * (adx + ady);
                    } else {
                        if (dy < -(r >> 1)) continue;
                        int adx = (dx < 0) ? -dx : dx;
                        int span = (dy + (r >> 1)) + 2;
                        if (adx > span) continue;
                        metric = adx * adx + dy * dy;
                    }
                    if (metric > r2) continue;

                    uint8_t col;
                    if (metric >= inner_r2) {
                        col = (uint8_t)(base_col + 2);
                    } else {
                        int shade = (dx <= spec_lim && dy <= spec_lim) ? 31 : (26 - ((metric * inv_r2) >> 8));
                        if (shade < 6)
                            shade = 6;
                        else if (shade > 31)
                            shade = 31;
                        col = (uint8_t)(base_col + shade);
                    }
                    bead_sprites[hue][shape][dy + r][dx + r] = col;
                }
            }
        }
    }
    sprites_built = true;
}

void beads_init(void) {
    build_bead_sprites();
    for (int i = 0; i < NUM_BEADS; i++) {
        uint32_t r1 = next_rand();
        uint32_t r2 = next_rand();
        int ang = (int)(r1 % 384U);
        int dist = 6 + (int)((r1 >> 10) % 68U);

        beads[i].x = bead_cos(ang) * dist;
        beads[i].y = bead_sin(ang) * dist;
        beads[i].vx = (int32_t)((int16_t)(r2 & 0xFFFFU)) * 2;
        beads[i].vy = (int32_t)((int16_t)(r2 >> 16)) * 2;
        beads[i].hue = (uint8_t)(i % 6);
        beads[i].shape = (uint8_t)(i % 3);
    }
}

void beads_upload_palette(void) {
    xv_prep();
    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    xmem_setw_next(0x0000);

    for (int hue = 0; hue < 6; hue++) {
        for (int s = 0; s < 32; s++) {
            uint16_t hi = (uint16_t)(4 + (s * 11) / 31);
            uint16_t md = (uint16_t)(hi >> 1);
            uint16_t lo = (uint16_t)(hi >> 3);
            uint16_t r = 0, g = 0, b = 0;
            switch (hue) {
            case 0:
                r = hi;
                g = lo;
                b = md;
                break;
            case 1:
                r = lo;
                g = md;
                b = hi;
                break;
            case 2:
                r = lo;
                g = hi;
                b = md;
                break;
            case 3:
                r = hi;
                g = hi;
                b = lo;
                break;
            case 4:
                r = hi;
                g = lo;
                b = hi;
                break;
            default:
                r = lo;
                g = hi;
                b = hi;
                break;
            }
            xmem_setw_next((uint16_t)((r << 8) | (g << 4) | b));
        }
    }

    for (int i = 193; i < 253; i++) {
        uint16_t v = (uint16_t)(6 + ((i - 193) * 9) / 60);
        xmem_setw_next((uint16_t)((v << 8) | (v << 4) | 0x0008U));
    }

    xmem_setw_next(0x0FF0);
    xmem_setw_next(0x00FF);
    xmem_setw_next(0x0FFF);
}

void beads_step(int angle_384, int shake_dx, int shake_dy) {
    int32_t gx = (bead_cos(angle_384 + 96) * 2400L) >> 16;
    int32_t gy = (bead_sin(angle_384 + 96) * 2400L) >> 16;

    if (shake_dx > 16) shake_dx = 16;
    if (shake_dx < -16) shake_dx = -16;
    if (shake_dy > 16) shake_dy = 16;
    if (shake_dy < -16) shake_dy = -16;

    int32_t imp_x = (int32_t)shake_dx * 8000L;
    int32_t imp_y = (int32_t)shake_dy * 8000L;
    const int32_t MAX_VEL = 3L << 16;
    const int32_t max_r = CHAMBER_R - SPRITE_R;
    const int32_t max_r2 = max_r * max_r;

    for (int i = 0; i < NUM_BEADS; i++) {
        bead_t *b = &beads[i];

        if (i & 1) {
            b->vx -= (gx >> 1) - imp_x;
            b->vy -= (gy >> 1) - imp_y;
        } else {
            b->vx += gx + imp_x;
            b->vy += gy + imp_y;
        }

        b->vx = (b->vx * 248) >> 8;
        b->vy = (b->vy * 248) >> 8;

        if (b->vx > MAX_VEL) b->vx = MAX_VEL;
        if (b->vx < -MAX_VEL) b->vx = -MAX_VEL;
        if (b->vy > MAX_VEL) b->vy = MAX_VEL;
        if (b->vy < -MAX_VEL) b->vy = -MAX_VEL;

        b->x += b->vx;
        b->y += b->vy;

        int32_t px = b->x >> 16;
        int32_t py = b->y >> 16;
        int32_t r2 = px * px + py * py;
        if (r2 > max_r2) {
            b->x = (b->x * 15) >> 4;
            b->y = (b->y * 15) >> 4;
            int32_t nx8 = (px * 256L) / max_r;
            int32_t ny8 = (py * 256L) / max_r;
            int32_t vn8 = ((b->vx >> 8) * nx8 + (b->vy >> 8) * ny8) >> 8;
            if (vn8 > 0) {
                int32_t bounce8 = (vn8 * 7) >> 2;
                b->vx -= bounce8 * nx8;
                b->vy -= bounce8 * ny8;
            }
        }
    }
}

void beads_render_to_tex(uint8_t *tex_buf, int scr_w, int scr_h) {
    (void)scr_h;
    /* Clear active 180x180 bead chamber window (x=70..249, y=30..209) */
    for (int py = 30; py < 210; py++) {
        memset(&tex_buf[py * scr_w + 70], 0, 180);
    }

    for (int i = 0; i < NUM_BEADS; i++) {
        const bead_t *b = &beads[i];
        int x0 = 160 + (int)(b->x >> 16) - SPRITE_R;
        int y0 = 120 + (int)(b->y >> 16) - SPRITE_R;
        //        uint8_t hue_add = (uint8_t)((b->hue + 1) << 5);

        for (int sy = 0; sy < SPRITE_DIM; sy++) {
            int py = y0 + sy;
            if (py < 30 || py >= 210) continue;
            const uint8_t *srow = bead_sprites[b->hue][b->shape][sy];
            uint8_t *drow = &tex_buf[py * scr_w + x0];

            for (int sx = 0; sx < SPRITE_DIM; sx++) {
                uint8_t sp = srow[sx];
                if (!sp) continue;
                int px = x0 + sx;
                if (px < 70 || px >= 250) continue;
                uint8_t ex = drow[sx];
                if (ex == 0) {
                    drow[sx] = sp;
                } else {
                    uint8_t old_hue = (uint8_t)((ex - 1U) >> 5);
                    uint8_t mix_hue = (uint8_t)((old_hue + b->hue + 1U) % 6U);
                    drow[sx] = (uint8_t)(29U + (mix_hue << 5));
                }
            }
        }
    }
}
