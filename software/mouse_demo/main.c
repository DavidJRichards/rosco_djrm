#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "xclock_gfx.h"
#include "ikbd_mouse.h"

#define HUD_X 6
#define HUD_Y (GFX_H - 10)
#define HUD_W 108
#define HUD_H 8

/* 8x8 4bpp arrow pointer (1 = white, 2 = black outline, 0 = transparent) */
static const uint8_t pointer_8x8[8][8] = {{1, 2, 0, 0, 0, 0, 0, 0}, {1, 1, 2, 0, 0, 0, 0, 0}, {1, 1, 1, 2, 0, 0, 0, 0},
                                          {1, 1, 1, 1, 2, 0, 0, 0}, {1, 1, 1, 1, 1, 2, 0, 0}, {1, 1, 1, 2, 2, 0, 0, 0},
                                          {1, 2, 1, 2, 0, 0, 0, 0}, {2, 0, 0, 2, 0, 0, 0, 0}};

static const uint8_t brush_colors[] = {COL_GREEN, COL_YELLOW, COL_CYAN, COL_RED, COL_MAGENTA, COL_WHITE};
#define NUM_COLORS (sizeof(brush_colors) / sizeof(brush_colors[0]))

static void draw_cursor(int x, int y) {
    for (int dy = 0; dy < 8; dy++) {
        int py = y + dy;
        if ((unsigned)py >= GFX_H) continue;
        for (int dx = 0; dx < 8; dx++) {
            int px = x + dx;
            if ((unsigned)px >= GFX_W) continue;
            uint8_t p = pointer_8x8[dy][dx];
            if (p == 1) {
                gfx_pset(px, py, COL_WHITE);
            } else if (p == 2) {
                gfx_pset(px, py, COL_BLACK);
            }
        }
    }
}

static void update_hud(const mouse_t *m) {
    char buf[24];
    snprintf(buf, sizeof(buf), "X:%3d Y:%3d B:%d", m->x, m->y, m->buttons);
    gfx_fill_rect(HUD_X, HUD_Y, HUD_W, HUD_H, COL_NAVY);
    gfx_draw_str_5x7(HUD_X, HUD_Y, buf, COL_CYAN, 0xFF, 1);
    gfx_save_rect(HUD_X, HUD_Y, HUD_W, HUD_H);
}

static void draw_banner(uint8_t active_col, const mouse_t *m) {
    gfx_clear(COL_NAVY);
    gfx_draw_rect(0, 0, GFX_W, GFX_H, COL_CYAN);
    gfx_draw_str_5x7(8, 6, "L:DRAW  R:ERASE  SPACE:COLOR  C:CLEAR  Q:QUIT", COL_YELLOW, 0xFF, 1);

    /* Active color swatch in top-right corner */
    gfx_fill_rect(GFX_W - 16, 4, 10, 10, active_col);
    gfx_draw_rect(GFX_W - 16, 4, 10, 10, COL_WHITE);

    gfx_save_background();
    update_hud(m);
    gfx_present();
}

static void update_swatch(uint8_t active_col) {
    gfx_fill_rect(GFX_W - 16, 4, 10, 10, active_col);
    gfx_draw_rect(GFX_W - 16, 4, 10, 10, COL_WHITE);
    gfx_save_rect(GFX_W - 16, 4, 10, 10);
    gfx_present_rect(GFX_W - 16, 4, 10, 10);
}

void kmain(void) {
    mouse_t mouse;

    if (!mouse_init(&mouse, GFX_W, GFX_H)) {
        mcPrintln("ERROR: IKBD TSR not found!");
        return;
    }

    uint8_t color_idx = 0;
    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);
    draw_banner(brush_colors[color_idx], &mouse);

    int prev_x = mouse.x;
    int prev_y = mouse.y;
    draw_cursor(mouse.x, mouse.y);
    gfx_present_rect(mouse.x, mouse.y, 8, 8);

    while (true) {
        mouse_update(&mouse);

        bool moved = (mouse.x != prev_x) || (mouse.y != prev_y);
        bool ldown = mouse_down(&mouse, MOUSE_BTN_LEFT);
        bool rdown = mouse_down(&mouse, MOUSE_BTN_RIGHT);

        if (moved || ldown || rdown) {
            /* 1. Erase old cursor in RAM framebuffer */
            gfx_restore_rect(prev_x, prev_y, 8, 8);

            int min_x = (prev_x < mouse.x) ? prev_x : mouse.x;
            int min_y = (prev_y < mouse.y) ? prev_y : mouse.y;
            int max_x = ((prev_x > mouse.x) ? prev_x : mouse.x) + 8;
            int max_y = ((prev_y > mouse.y) ? prev_y : mouse.y) + 8;

            /* Keep top 16px toolbar and bottom 16px coordinate bar clear */
            if (ldown || rdown) {
                int x0 = prev_x, y0 = prev_y;
                int x1 = mouse.x, y1 = mouse.y;
                int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
                int sx = (x0 < x1) ? 1 : -1;
                int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
                int sy = (y0 < y1) ? 1 : -1;
                int err = dx + dy;

                for (;;) {
                    int gx = (x0 / 8) * 8;
                    int gy = (y0 / 8) * 8;
                    if (gy >= 16 && gy < (GFX_H - 16)) {
                        if (ldown) {
                            uint8_t col = brush_colors[color_idx];
                            gfx_fill_rect(gx, gy, 8, 8, col);
                            gfx_draw_rect(gx, gy, 8, 8, (col == COL_WHITE) ? COL_CYAN : COL_WHITE);
                        } else {
                            gfx_fill_rect(gx, gy, 8, 8, COL_NAVY);
                        }
                        gfx_save_rect(gx, gy, 8, 8);

                        if (gx < min_x) min_x = gx;
                        if (gy < min_y) min_y = gy;
                        if (gx + 8 > max_x) max_x = gx + 8;
                        if (gy + 8 > max_y) max_y = gy + 8;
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

            /* 2. Update live X/Y/Button readout and include it in the dirty box */
            update_hud(&mouse);
            if (HUD_X < min_x) min_x = HUD_X;
            if (HUD_Y < min_y) min_y = HUD_Y;
            if (HUD_X + HUD_W > max_x) max_x = HUD_X + HUD_W;
            if (HUD_Y + HUD_H > max_y) max_y = HUD_Y + HUD_H;

            /* 3. Draw cursor at new position and blit combined dirty box */
            draw_cursor(mouse.x, mouse.y);
            gfx_present_rect(min_x, min_y, max_x - min_x, max_y - min_y);

            prev_x = mouse.x;
            prev_y = mouse.y;
        }

        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q') {
                break;
            } else if (ch == ' ') {
                color_idx = (color_idx + 1) % NUM_COLORS;
                update_swatch(brush_colors[color_idx]);
            } else if (ch >= '1' && ch <= '6') {
                color_idx = (uint8_t)(ch - '1');
                update_swatch(brush_colors[color_idx]);
            } else if (ch == 'c' || ch == 'C') {
                draw_banner(brush_colors[color_idx], &mouse);
                draw_cursor(mouse.x, mouse.y);
                gfx_present_rect(mouse.x, mouse.y, 8, 8);
                prev_x = mouse.x;
                prev_y = mouse.y;
            }
        }
    }

    gfx_restore_console(saved_w, saved_tc);
}
