#include "kaleido_beads.h"
#include <string.h>
#include "xosera_m68k_api.h"

//#define NUM_BEADS      32
#define NUM_BEADS 56
#define CHAMBER_R      88
#define CHAMBER_R_SQ   (CHAMBER_R * CHAMBER_R)

typedef struct {
    int32_t x, y;     /* 16.16 fixed-point relative to chamber center (0, 0) */
    int32_t vx, vy;   /* 16.16 fixed-point velocity */
    int8_t  rad;      /* Radius in pixels (5..10) */
    uint8_t hue;      /* 0..5 jewel color family */
    uint8_t shape;    /* 0 = round bead, 1 = diamond shard, 2 = triangle shard */
    uint8_t pad;
} bead_t;

static bead_t beads[NUM_BEADS];
static uint32_t rng_state = 0x5A17C0DEUL;

/* Quarter-wave sine LUT (0..96 in 384-step circle, 16.16 fixed-point) */
static const int32_t BEAD_SIN_Q1[97] = {
        0,  1072,  2144,  3216,  4286,  5356,  6424,  7490,  8555,  9616, 10676, 11732,
    12785, 13835, 14881, 15924, 16962, 17996, 19024, 20048, 21066, 22078, 23085, 24085,
    25080, 26067, 27048, 28021, 28987, 29946, 30896, 31838, 32768, 33696, 34612, 35519,
    36410, 37298, 38176, 39040, 39898, 40746, 41582, 42404, 43220, 44024, 44816, 45596,
    46341, 47118, 47858, 48586, 49302, 50004, 50692, 51368, 52030, 52678, 53312, 53932,
    54538, 55130, 55706, 56268, 56756, 57348, 57866, 58368, 58854, 59326, 59782, 60222,
    60646, 61054, 61446, 61822, 62182, 62526, 62854, 63166, 63460, 63738, 64000, 64246,
    64474, 64686, 64882, 65060, 65222, 65366, 65494, 65606, 65536, 65536, 65536, 65536,
    65536
};

static int32_t bead_sin(int a) {
    a %= 384;
    if (a < 0) a += 384;
    if (a < 96)  return  BEAD_SIN_Q1[a];
    if (a < 192) return  BEAD_SIN_Q1[192 - a];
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

static uint8_t isqrt_u32(uint32_t n) {
    if (n == 0) return 0;
    uint32_t x = n;
    uint32_t y = (x + 1U) >> 1;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return (uint8_t)x;
}

void beads_init(void) {
    for (int i = 0; i < NUM_BEADS; i++) {
        uint32_t r1 = next_rand();
        uint32_t r2 = next_rand();
        int ang = (int)(r1 % 384U);
        int dist = 10 + (int)((r1 >> 10) % 62U);

        beads[i].x     = bead_cos(ang) * dist;
        beads[i].y     = bead_sin(ang) * dist;
        beads[i].vx    = (int32_t)((int16_t)(r2 & 0xFFFFU)) * 2;
        beads[i].vy    = (int32_t)((int16_t)(r2 >> 16)) * 2;
//        beads[i].rad   = (int8_t)(5 + (i % 6));
        beads[i].rad   = (int8_t)(6 + (i % 7));
        beads[i].hue   = (uint8_t)(i % 6);
        beads[i].shape = (uint8_t)(i % 3);
    }
}

void beads_upload_palette(void) {
    xv_prep();
    xmem_setw_next_addr(XR_COLOR_A_ADDR);

    /* Index 0: Pure black velvet background */
    xmem_setw_next(0x0000);

    /* 6 Jewel-tone families x 32 brightness levels (indices 1..192) */
    for (int hue = 0; hue < 6; hue++) {
        for (int s = 0; s < 32; s++) {
            uint16_t hi = (uint16_t)(4 + (s * 11) / 31); /* 4..15 */
            uint16_t md = (uint16_t)(hi >> 1);
            uint16_t lo = (uint16_t)(hi >> 3);
            uint16_t r = 0, g = 0, b = 0;
            switch (hue) {
                case 0: r = hi; g = lo; b = md; break; /* Ruby */
                case 1: r = lo; g = md; b = hi; break; /* Sapphire */
                case 2: r = lo; g = hi; b = md; break; /* Emerald */
                case 3: r = hi; g = hi; b = lo; break; /* Burnished Gold */
                case 4: r = hi; g = lo; b = hi; break; /* Amethyst */
                default: r = lo; g = hi; b = hi; break; /* Turquoise */
            }
            xmem_setw_next((uint16_t)((r << 8) | (g << 4) | b));
        }
    }

    /* Indices 193..252: Warm sunlit glass highlights */
    for (int i = 193; i < 253; i++) {
        uint16_t v = (uint16_t)(6 + ((i - 193) * 9) / 60);
        xmem_setw_next((uint16_t)((v << 8) | (v << 4) | 0x0008U));
    }

    /* Bezel rim colors (253..255) */
    xmem_setw_next(0x0FF0); /* 253 = Gold */
    xmem_setw_next(0x00FF); /* 254 = Cyan */
    xmem_setw_next(0x0FFF); /* 255 = Pure White */
}

#undef CHAMBER_R
#define CHAMBER_R 68

void beads_step(int angle_384, int shake_dx, int shake_dy) {
    /* Gentle rotating gravity (~0.03 px/frame^2) so beads drift slowly across the chamber */
    int32_t gx = (bead_cos(angle_384 + 96) * 1800L) >> 16;
    int32_t gy = (bead_sin(angle_384 + 96) * 1800L) >> 16;

    if (shake_dx >  16) shake_dx =  16;
    if (shake_dx < -16) shake_dx = -16;
    if (shake_dy >  16) shake_dy =  16;
    if (shake_dy < -16) shake_dy = -16;

    int32_t imp_x = (int32_t)shake_dx * 8000L;
    int32_t imp_y = (int32_t)shake_dy * 8000L;

    const int32_t MAX_VEL = 3L << 16;

    for (int i = 0; i < NUM_BEADS; i++) {
        bead_t *b = &beads[i];

//        b->vx += gx + imp_x;
//        b->vy += gy + imp_y;
        if (i & 1) {
            /* Lighter jewel shards & bubbles drift gently opposite to heavy glass beads */
            b->vx -= (gx >> 1) - imp_x;
            b->vy -= (gy >> 1) - imp_y;
        } else {
            b->vx += gx + imp_x;
            b->vy += gy + imp_y;
        }

        /* Smooth oil damping (~0.97x) */
        b->vx = (b->vx * 248) >> 8;
        b->vy = (b->vy * 248) >> 8;

        if (b->vx >  MAX_VEL) b->vx =  MAX_VEL;
        if (b->vx < -MAX_VEL) b->vx = -MAX_VEL;
        if (b->vy >  MAX_VEL) b->vy =  MAX_VEL;
        if (b->vy < -MAX_VEL) b->vy = -MAX_VEL;

        b->x += b->vx;
        b->y += b->vy;

        /* Safe circular wall bounce inside CHAMBER_R (68 px) */
        int32_t px = b->x >> 16;
        int32_t py = b->y >> 16;
        int32_t max_r = (int32_t)(CHAMBER_R - b->rad);
        if (max_r < 16) max_r = 16;

        int32_t r2 = px * px + py * py;
        if (r2 > max_r * max_r) {
            b->x = (b->x * 15) >> 4;
            b->y = (b->y * 15) >> 4;

            int32_t nx8 = (px * 256L) / max_r;
            int32_t ny8 = (py * 256L) / max_r;
            if (nx8 >  256) nx8 =  256;
            if (nx8 < -256) nx8 = -256;
            if (ny8 >  256) ny8 =  256;
            if (ny8 < -256) ny8 = -256;

            int32_t vx8 = b->vx >> 8;
            int32_t vy8 = b->vy >> 8;
            int32_t vn8 = (vx8 * nx8 + vy8 * ny8) >> 8;

            if (vn8 > 0) {
                int32_t bounce8 = (vn8 * 7) >> 2;
                b->vx -= bounce8 * nx8;
                b->vy -= bounce8 * ny8;
            }
        }
    }
}

/* Stamp a translucent jewel bead / shard into the 192x192 center of tex_buf */
static void draw_bead(uint8_t *tex_buf, int scr_w, const bead_t *b) {
    int cx = 160 + (int)(b->x >> 16);
    int cy = 120 + (int)(b->y >> 16);
    int r  = b->rad;
    int r2 = r * r;
    int inner_r2 = (r - 1) * (r - 1);
    uint8_t base_col = (uint8_t)(1 + b->hue * 32);

    for (int dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        if (py < 24 || py >= 216) continue;
        uint8_t *row = &tex_buf[py * scr_w];

        for (int dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            if (px < 64 || px >= 256) continue;

            int metric;
            if (b->shape == 0) {
                /* Round jewel bead */
                metric = dx * dx + dy * dy;
            } else if (b->shape == 1) {
                /* Faceted diamond shard */
                int adx = (dx < 0) ? -dx : dx;
                int ady = (dy < 0) ? -dy : dy;
                metric = (adx + ady) * (adx + ady);
            } else {
                /* Triangular glass shard */
                if (dy < -r / 2) continue;
                int adx = (dx < 0) ? -dx : dx;
                int span = (dy + r / 2) + 2;
                if (adx > span) continue;
                metric = adx * adx + dy * dy;
            }

            if (metric > r2) continue;

            if (metric >= inner_r2) {
                /* Dark lead/shadow rim around glass edge */
                row[px] = (uint8_t)(base_col + 2);
            } else {
                /* Faceted shading + specular highlight in upper-left */
                int shade = 26 - ((metric * 16) / (r2 > 0 ? r2 : 1));
                if (dx <= -r / 3 && dy <= -r / 3) {
                    shade = 31; /* Bright specular glint */
                }
                if (shade < 6) shade = 6;
                if (shade > 31) shade = 31;

                uint8_t existing = row[px];
                uint8_t new_px   = (uint8_t)(base_col + shade);
                if (existing == 0 || existing > 192) {
                    row[px] = new_px;
                } else {
                    uint8_t old_hue = (uint8_t)((existing - 1) / 32);
                    uint8_t mix_hue = (uint8_t)((old_hue + b->hue + 1) % 6);
                    row[px] = (uint8_t)(1 + mix_hue * 32 + 28);
                }
            }
        }
    }
}

void beads_render_to_tex(uint8_t *tex_buf, int scr_w, int scr_h) {
    (void)scr_h;
    /* Clear only the 192x192 active chamber window in tex_buf */
    for (int py = 24; py < 216; py++) {
        memset(&tex_buf[py * scr_w + 64], 0, 192);
    }

    for (int i = 0; i < NUM_BEADS; i++) {
        draw_bead(tex_buf, scr_w, &beads[i]);
    }
}
