#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>
#include "xclock_gfx.h"

#define GRID_W   76
#define GRID_H   46
#define CELL_PX  4
#define GRID_X0  8
#define GRID_Y0  26

static uint8_t grid[GRID_H][GRID_W];      /* 0 = dead, 1..3 = alive age */
static uint8_t next_grid[GRID_H][GRID_W];
static bool    sd_ready = false;

typedef struct {
    const char *name;
    uint8_t     w;
    uint8_t     h;
    const char *rows[16];
} pattern_t;

static const pattern_t patterns[] = {
    { "GLIDER", 3, 3, {
        ".O.",
        "..O",
        "OOO"
    }},
    { "LWSS", 5, 4, {
        ".O..O",
        "O....",
        "O...O",
        "OOOO."
    }},
    { "R-PENTOMINO", 3, 3, {
        ".OO",
        "OO.",
        ".O."
    }},
    { "PULSAR", 13, 13, {
        "..OOO...OOO..",
        ".............",
        "O....O.O....O",
        "O....O.O....O",
        "O....O.O....O",
        "..OOO...OOO..",
        ".............",
        "..OOO...OOO..",
        "O....O.O....O",
        "O....O.O....O",
        "O....O.O....O",
        ".............",
        "..OOO...OOO.."
    }},
    { "GOSPER GUN", 36, 9, {
        "........................O...........",
        "......................O.O...........",
        "............OO......OO............OO",
        "...........O...O....OO............OO",
        "OO........O.....O...OO..............",
        "OO........O...O.OO....O.O...........",
        "..........O.....O.......O...........",
        "...........O...O....................",
        "............OO......................"
    }}
};

#define NUM_PATTERNS (sizeof(patterns) / sizeof(patterns[0]))

static void stamp_pattern(uint8_t pat_idx, int cx, int cy) {
    const pattern_t *p = &patterns[pat_idx % NUM_PATTERNS];
    int ox = cx - (p->w / 2);
    int oy = cy - (p->h / 2);
    for (uint8_t r = 0; r < p->h; r++) {
        const char *row = p->rows[r];
        for (uint8_t c = 0; row[c] != '\0'; c++) {
            if (row[c] == 'O') {
                int gx = (ox + c + GRID_W) % GRID_W;
                int gy = (oy + r + GRID_H) % GRID_H;
                grid[gy][gx] = 1;
            }
        }
    }
}

static void seed_random(uint32_t seed) {
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            seed = seed * 1664525UL + 1013904223UL;
            grid[y][x] = ((seed >> 29) == 0) ? 1 : 0; /* ~12.5% density */
        }
    }
}

static bool save_pattern_sd(void) {
    if (!sd_ready) {
        sd_ready = (SD_check_support() && SD_FAT_initialize());
    }
    if (!sd_ready) return false;

    FILE *f = fl_fopen("/XLIFE.PAT", "wb");
    if (!f) return false;

    for (int y = 0; y < GRID_H; y++) {
        char line[GRID_W + 2];
        for (int x = 0; x < GRID_W; x++) {
            line[x] = grid[y][x] ? 'O' : '.';
        }
        line[GRID_W]     = '\n';
        line[GRID_W + 1] = '\0';
        fl_fwrite(line, 1, GRID_W + 1, f);
    }
    fl_fclose(f);
    return true;
}

static bool load_pattern_sd(void) {
    if (!sd_ready) {
        sd_ready = (SD_check_support() && SD_FAT_initialize());
    }
    if (!sd_ready) return false;

    FILE *f = fl_fopen("/XLIFE.PAT", "rb");
    if (!f) return false;

    memset(grid, 0, sizeof(grid));
    char line[GRID_W + 8];
    int y = 0;
    while (y < GRID_H && fl_fgets(line, sizeof(line), f)) {
        for (int x = 0; x < GRID_W && line[x] != '\0' && line[x] != '\n' && line[x] != '\r'; x++) {
            grid[y][x] = (line[x] == 'O' || line[x] == '1') ? 1 : 0;
        }
        y++;
    }
    fl_fclose(f);
    return true;
}

static uint16_t step_generation(void) {
    uint16_t pop = 0;

    for (int y = 0; y < GRID_H; y++) {
        const uint8_t *row_m = grid[(y == 0) ? (GRID_H - 1) : (y - 1)];
        const uint8_t *row_0 = grid[y];
        const uint8_t *row_p = grid[(y == GRID_H - 1) ? 0 : (y + 1)];
        uint8_t       *dst   = next_grid[y];

        for (int x = 0; x < GRID_W; x++) {
            int xm = (x == 0) ? (GRID_W - 1) : (x - 1);
            int xp = (x == GRID_W - 1) ? 0 : (x + 1);

            uint8_t n = (row_m[xm] != 0) + (row_m[x] != 0) + (row_m[xp] != 0) +
                        (row_0[xm] != 0) +                   (row_0[xp] != 0) +
                        (row_p[xm] != 0) + (row_p[x] != 0) + (row_p[xp] != 0);

            uint8_t cur = row_0[x];
            if (cur) {
                if (n == 2 || n == 3) {
                    dst[x] = (cur < 3) ? (uint8_t)(cur + 1) : 3;
                    pop++;
                } else {
                    dst[x] = 0;
                }
            } else {
                if (n == 3) {
                    dst[x] = 1;
                    pop++;
                } else {
                    dst[x] = 0;
                }
            }
        }
    }
    memcpy(grid, next_grid, sizeof(grid));
    return pop;
}

static void draw_cell(int x, int y, bool has_cursor) {
    int px = GRID_X0 + x * CELL_PX;
    int py = GRID_Y0 + y * CELL_PX;
    uint8_t v = grid[y][x];
    uint8_t col = (v == 0) ? COL_BLACK
                : (v == 1) ? COL_GREEN
                : (v == 2) ? COL_CYAN
                           : COL_YELLOW;

    if (has_cursor) {
        gfx_draw_rect(px - 1, py - 1, CELL_PX + 1, CELL_PX + 1, COL_RED);
        gfx_fill_rect(px, py, CELL_PX - 1, CELL_PX - 1, col);
    } else {
        /* Only clear 1-px border if cursor was previously here; otherwise just fill 3x3 cell */
        gfx_fill_rect(px, py, CELL_PX - 1, CELL_PX - 1, col);
    }
}

static uint8_t drawn_grid[GRID_H][GRID_W];
static int     prev_cur_x   = -1;
static int     prev_cur_y   = -1;
static bool    prev_running = false;

static void render_all(uint32_t gen, uint16_t pop, bool running, uint8_t pat_idx,
                       int cur_x, int cur_y, const char *msg, bool force_full) {
    if (force_full) {
        memset(drawn_grid, 0xFF, sizeof(drawn_grid));
        prev_cur_x = -1;
        prev_cur_y = -1;
    }

    /* Redraw full header bar only when mode/pattern/message changes; otherwise update GEN/POP only */
    if (force_full || msg != NULL || running != prev_running) {
        gfx_fill_rect(6, 6, 308, 16, COL_BLACK);
        char hdr[56];
        snprintf(hdr, sizeof(hdr), "GEN:%lu POP:%u %s [%s]",
                 (unsigned long)gen, (unsigned)pop,
                 running ? "RUN" : "EDIT",
                 msg ? msg : patterns[pat_idx].name);
        gfx_draw_str_5x7(10, 10, hdr, running ? COL_GREEN : COL_YELLOW, 0xFF, 1);
        if (!force_full) gfx_present_rect(6, 6, 308, 16);
    } else {
	    gfx_fill_rect(10, 10, 96, 8, COL_BLACK);
	    char cnt[28];
	    snprintf(cnt, sizeof(cnt), "GEN:%lu POP:%u", (unsigned long)gen, (unsigned)pop);
	    gfx_draw_str_5x7(10, 10, cnt, COL_GREEN, 0xFF, 1);
	    gfx_present_rect(10, 10, 96, 8);
    }

    int band_y0 = -1, band_y1 = -1, band_x0 = GRID_W, band_x1 = -1;

    for (int y = 0; y < GRID_H; y++) {
        int row_x0 = GRID_W, row_x1 = -1;
        for (int x = 0; x < GRID_W; x++) {
            bool is_cur  = (!running && x == cur_x && y == cur_y);
            bool was_cur = (!prev_running && x == prev_cur_x && y == prev_cur_y);
            uint8_t v    = grid[y][x];

            if (force_full || v != drawn_grid[y][x] || is_cur || was_cur) {
                if (was_cur && !is_cur) {
                    int cpx = GRID_X0 + x * CELL_PX - 1;
                    int cpy = GRID_Y0 + y * CELL_PX - 1;
                    gfx_draw_rect(cpx, cpy, CELL_PX + 1, CELL_PX + 1, COL_BLACK);
                }
                draw_cell(x, y, is_cur);
                drawn_grid[y][x] = v;
                if (x < row_x0) row_x0 = x;
                if (x > row_x1) row_x1 = x;
            }
        }

        if (!force_full) {
            if (row_x1 >= row_x0) {
                if (band_y0 < 0) band_y0 = y;
                band_y1 = y;
                if (row_x0 < band_x0) band_x0 = row_x0;
                if (row_x1 > band_x1) band_x1 = row_x1;
            } else if (band_y0 >= 0) {
                int bx = GRID_X0 + band_x0 * CELL_PX - 1;
                int by = GRID_Y0 + band_y0 * CELL_PX - 1;
                int bw = (band_x1 - band_x0 + 1) * CELL_PX + 2;
                int bh = (band_y1 - band_y0 + 1) * CELL_PX + 2;
                gfx_present_rect(bx, by, bw, bh);
                band_y0 = -1; band_x0 = GRID_W; band_x1 = -1;
            }
        }
    }
    if (!force_full && band_y0 >= 0) {
        int bx = GRID_X0 + band_x0 * CELL_PX - 1;
        int by = GRID_Y0 + band_y0 * CELL_PX - 1;
        int bw = (band_x1 - band_x0 + 1) * CELL_PX + 2;
        int bh = (band_y1 - band_y0 + 1) * CELL_PX + 2;
        gfx_present_rect(bx, by, bw, bh);
    }

    prev_cur_x   = cur_x;
    prev_cur_y   = cur_y;
    prev_running = running;

    if (force_full) {
        gfx_present();
    }
}

static uint16_t count_pop(void) {
    uint16_t p = 0;
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            if (grid[y][x]) p++;
        }
    }
    return p;
}

void kmain(void) {
    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);

    gfx_clear(COL_NAVY);
    gfx_draw_rect(4, 4, 312, 232, COL_CYAN);
    gfx_draw_rect(GRID_X0 - 2, GRID_Y0 - 2, GRID_W * CELL_PX + 3, GRID_H * CELL_PX + 3, COL_TEAL);
    gfx_fill_rect(GRID_X0 - 1, GRID_Y0 - 1, GRID_W * CELL_PX + 1, GRID_H * CELL_PX + 1, COL_BLACK);
    gfx_draw_str_5x7(10, 216, "[SPACE] RUN/EDIT [WASD] MOVE [X] CELL [I] STAMP", COL_SILVER, 0xFF, 1);
    gfx_draw_str_5x7(10, 226, "[P] PAT [N] STEP [R] RAND [C] CLR [W/L] SD [Q]", COL_SILVER, 0xFF, 1);

    memset(grid, 0, sizeof(grid));
    uint8_t  pat_idx = 4; /* Start with Gosper Glider Gun */
    int      cur_x   = 22;
    int      cur_y   = 12;
    uint32_t gen     = 0;
    bool     running = true;

    stamp_pattern(pat_idx, cur_x, cur_y);
    uint16_t pop = count_pop();
    render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, true);

    while (true) {
        while (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q' || ch == 27) {
                gfx_restore_console(saved_w, saved_tc);
                return;
            } else if (ch == ' ') {
                running = !running;
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
            } else if (ch == 'w' || ch == 'W') {
                if (running) {
                    bool ok = save_pattern_sd();
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, ok ? "SAVED /XLIFE.PAT" : "SD SAVE ERR", false);
                } else {
                    cur_y = (cur_y > 0) ? (cur_y - 1) : (GRID_H - 1);
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
                }
            } else if (ch == 's' || ch == 'S') {
                if (running) {
                    bool ok = save_pattern_sd();
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, ok ? "SAVED /XLIFE.PAT" : "SD SAVE ERR", false);
                } else {
                    cur_y = (cur_y + 1) % GRID_H;
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
                }
            } else if (ch == 'a' || ch == 'A') {
                if (!running) {
                    cur_x = (cur_x > 0) ? (cur_x - 1) : (GRID_W - 1);
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
                }
            } else if (ch == 'd' || ch == 'D') {
                if (!running) {
                    cur_x = (cur_x + 1) % GRID_W;
                    render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
                }
            } else if (ch == 'x' || ch == 'X' || ch == '\r' || ch == '\n') {
                grid[cur_y][cur_x] = grid[cur_y][cur_x] ? 0 : 1;
                pop = count_pop();
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
            } else if (ch == 'p' || ch == 'P') {
                pat_idx = (uint8_t)((pat_idx + 1) % NUM_PATTERNS);
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, true);
            } else if (ch == 'i' || ch == 'I') {
                stamp_pattern(pat_idx, cur_x, cur_y);
                pop = count_pop();
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
            } else if (ch == 'n' || ch == 'N') {
                running = false;
                pop = step_generation();
                gen++;
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
            } else if (ch == 'r' || ch == 'R') {
                seed_random(gen + 0x12345UL);
                gen = 0;
                pop = count_pop();
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, "RANDOM", false);
            } else if (ch == 'c' || ch == 'C') {
                memset(grid, 0, sizeof(grid));
                gen = 0;
                pop = 0;
                running = false;
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, "CLEARED", false);
            } else if (ch == 'l' || ch == 'L') {
                bool ok = load_pattern_sd();
                gen = 0;
                pop = count_pop();
                running = false;
                render_all(gen, pop, running, pat_idx, cur_x, cur_y, ok ? "LOADED /XLIFE.PAT" : "SD LOAD ERR", false);
            }
        }

        if (running) {
            pop = step_generation();
            gen++;
            render_all(gen, pop, running, pat_idx, cur_x, cur_y, NULL, false);
        } else {
            mcBusywait(10000);
        }
    }
}
