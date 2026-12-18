#if 0
#include <stdint.h>
#include <stdbool.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include "ikbd_mouse.h"

#define SCREEN_W 640
#define SCREEN_H 480
#define COLS     (SCREEN_W / 8)
#define ROWS     (SCREEN_H / 8)

/* 8x8 4bpp arrow cursor (15 = white, 0 = transparent) */
static const uint16_t cursor_words[16] = {
    0xF000, 0x0000,
    0xFF00, 0x0000,
    0xFFF0, 0x0000,
    0xFFFF, 0x0000,
    0xFFF0, 0x0000,
    0xFF00, 0x0000,
    0xF000, 0x0000,
    0x0000, 0x0000
};

static uint16_t saved_pa_gfx;
static uint16_t saved_pa_tile;
static uint16_t saved_pa_disp;
static uint16_t saved_pa_len;
static uint16_t saved_pb_gfx;

static void clear_canvas(void) {
    xv_prep();
    xmem_setw_next_addr(0x0000);
    for (int i = 0; i < COLS * ROWS; i++) {
        xmem_setw_next(0x0F20); /* White on black space using ROM font */
    }
}

static void gfx_enter(void) {
    xv_prep();
    xwait_not_vblank();
    xwait_vblank();

    saved_pa_gfx  = xreg_getw(PA_GFX_CTRL);
    saved_pa_tile = xreg_getw(PA_TILE_CTRL);
    saved_pa_disp = xreg_getw(PA_DISP_ADDR);
    saved_pa_len  = xreg_getw(PA_LINE_LEN);
    saved_pb_gfx  = xreg_getw(PB_GFX_CTRL);

    /* Playfield A: 80x60 1bpp text/tile canvas using built-in 8x8 font at Tile RAM 0x0000 */
    xreg_setw(PA_GFX_CTRL, MAKE_GFX_CTRL(0x00, 0, GFX_1_BPP, 0, 0, 0));
    xreg_setw(PA_TILE_CTRL, MAKE_TILE_CTRL(0x0000, 0, 1, 8));
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, COLS);
    xreg_setw(PA_H_SCROLL, 0);
    xreg_setw(PA_V_SCROLL, 0);

    clear_canvas();

    /* Playfield B palette: color 0 = transparent (0x0000), color 15 = opaque white (0xFFFF) */
    xmem_setw(XR_COLOR_B_ADDR + 0, 0x0000);
    xmem_setw(XR_COLOR_B_ADDR + 15, 0xFFFF);

    /* Playfield B: 4bpp cursor overlay reading Tile RAM at 0x0000 (disp_vram = 0!) */
    xreg_setw(PB_GFX_CTRL, MAKE_GFX_CTRL(0x00, 0, GFX_4_BPP, 0, 0, 0));
    xreg_setw(PB_TILE_CTRL, MAKE_TILE_CTRL(0x0000, 0, 0, 8));
    xreg_setw(PB_DISP_ADDR, 0x2000);
    xreg_setw(PB_LINE_LEN, COLS);

    /* Clear Playfield B map (VRAM 0x2000) to Tile 0 (transparent) */
    xmem_setw_next_addr(0x2000);
    for (int i = 0; i < COLS * ROWS; i++) {
        xmem_setw_next(0x0000);
    }

    /* Upload cursor glyph into Tile RAM Tile 1 (XR_TILE_ADDR + 0x0010, NOT + 0x4010!) */
    xmem_setw_next_addr(XR_TILE_ADDR + 0x0010);
    for (int i = 0; i < 16; i++) {
        xmem_setw_next(cursor_words[i]);
    }

    /* Place Tile 1 at top-left (0,0) of Playfield B */
    xmem_setw(0x2000, 0x0001);
}

static void gfx_leave(void) {
    xv_prep();
    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(PB_GFX_CTRL, saved_pb_gfx);
    xreg_setw(PB_H_SCROLL, 0);
    xreg_setw(PB_V_SCROLL, 0);

    xreg_setw(PA_GFX_CTRL, saved_pa_gfx);
    xreg_setw(PA_TILE_CTRL, saved_pa_tile);
    xreg_setw(PA_DISP_ADDR, saved_pa_disp);
    xreg_setw(PA_LINE_LEN, saved_pa_len);
    mcPrint("\033c");
}

void kmain(void) {
    mouse_t mouse;

    if (!mouse_init(&mouse, SCREEN_W, SCREEN_H)) {
        mcPrintln("ERROR: IKBD TSR not found!");
        return;
    }

    gfx_enter();
    xv_prep();

    while (true) {
        xwait_not_vblank();
        xwait_vblank();

        mouse_update(&mouse);

        /* Glide Playfield B (0,0) cursor tile to (mouse.x, mouse.y) */
        xreg_setw(PB_H_SCROLL, (uint16_t)(-mouse.x) & 0x03FF);
        xreg_setw(PB_V_SCROLL, (uint16_t)(-mouse.y) & 0x03FF);

        if (mouse_down(&mouse, MOUSE_BTN_LEFT)) {
            uint16_t tx = (uint16_t)mouse.x / 8;
            uint16_t ty = (uint16_t)mouse.y / 8;
            xmem_setw((ty * COLS) + tx, 0x2FDB); /* Solid block char */
        }

        if (mouse_pressed(&mouse, MOUSE_BTN_RIGHT)) {
            clear_canvas();
        }

        if (mcCheckchar() && mcReadchar() == 0x1B) {
            break;
        }
    }

    gfx_leave();
}
//#else
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <machine.h>
#include "ikbd_mouse.h"

void kmain(void) {
    mouse_t mouse;

    if (!mouse_init(&mouse, 640, 480)) {
        mcPrintln("ERROR: IKBD TSR not found!");
        return;
    }

    mcPrintln("Mouse text test: move mouse / click buttons, ESC to quit.");
    int16_t lx = -1, ly = -1;
    uint8_t lb = 0xFF;

    while (true) {
        mouse_update(&mouse);
        if (mouse.x != lx || mouse.y != ly || mouse.buttons != lb) {
            char buf[64];
            snprintf(buf, sizeof(buf), "\rX=%3d  Y=%3d  BTN=0x%02X   ",
                     mouse.x, mouse.y, mouse.buttons);
            mcPrint(buf);
            lx = mouse.x;
            ly = mouse.y;
            lb = mouse.buttons;
        }
        if (mcCheckchar() && mcReadchar() == 0x1B) {
            break;
        }
    }
    mcPrintln("\r\nDone.");
}
#else
#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "xclock_gfx.h"
#include "ikbd_mouse.h"

/* 8x8 4bpp arrow pointer (1 = white, 2 = red outline, 0 = transparent) */
static const uint8_t pointer_8x8[8][8] = {
    {1, 2, 0, 0, 0, 0, 0, 0},
    {1, 1, 2, 0, 0, 0, 0, 0},
    {1, 1, 1, 2, 0, 0, 0, 0},
    {1, 1, 1, 1, 2, 0, 0, 0},
    {1, 1, 1, 1, 1, 2, 0, 0},
    {1, 1, 1, 2, 2, 0, 0, 0},
    {1, 2, 1, 2, 0, 0, 0, 0},
    {2, 0, 0, 2, 0, 0, 0, 0}
};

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
                gfx_pset(px, py, COL_RED);
            }
        }
    }
}

static void draw_banner(void) {
    gfx_clear(COL_NAVY);
    gfx_draw_rect(0, 0, GFX_W, GFX_H, COL_CYAN);
    gfx_draw_str_5x7(10, 8, "MOUSE DEMO: L-CLICK DRAW  R-CLICK CLEAR  Q QUIT", COL_YELLOW, 0xFF, 1);
    gfx_save_background();
    gfx_present();
}

void kmain(void) {
    mouse_t mouse;

    if (!mouse_init(&mouse, GFX_W, GFX_H)) {
        mcPrintln("ERROR: IKBD TSR not found!");
        return;
    }

    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);
    draw_banner();

    int prev_x = mouse.x;
    int prev_y = mouse.y;
    draw_cursor(mouse.x, mouse.y);
    gfx_present_rect(mouse.x, mouse.y, 8, 8);

    while (true) {
        mouse_update(&mouse);

        bool moved = (mouse.x != prev_x) || (mouse.y != prev_y);
        bool ldown = mouse_down(&mouse, MOUSE_BTN_LEFT);
        bool rpress = mouse_pressed(&mouse, MOUSE_BTN_RIGHT);

        if (rpress) {
            draw_banner();
            draw_cursor(mouse.x, mouse.y);
            gfx_present_rect(mouse.x, mouse.y, 8, 8);
            prev_x = mouse.x;
            prev_y = mouse.y;
        } else if (moved || ldown) {
            /* 1. Erase old cursor in RAM framebuffer */
            gfx_restore_rect(prev_x, prev_y, 8, 8);

            int min_x = (prev_x < mouse.x) ? prev_x : mouse.x;
            int min_y = (prev_y < mouse.y) ? prev_y : mouse.y;
            int max_x = ((prev_x > mouse.x) ? prev_x : mouse.x) + 8;
            int max_y = ((prev_y > mouse.y) ? prev_y : mouse.y) + 8;

            /* 2. Left click: draw permanent 8x8 block in RAM framebuffer */
            if (ldown) {
                int gx = (mouse.x / 8) * 8;
                int gy = (mouse.y / 8) * 8;
                gfx_fill_rect(gx, gy, 8, 8, COL_GREEN);
                gfx_draw_rect(gx, gy, 8, 8, COL_WHITE);
                gfx_save_rect(gx, gy, 8, 8); /* Commit block to clean background */
                if (gx < min_x) min_x = gx;
                if (gy < min_y) min_y = gy;
                if (gx + 8 > max_x) max_x = gx + 8;
                if (gy + 8 > max_y) max_y = gy + 8;
            }

            /* 3. Draw cursor at new position in RAM framebuffer */
            draw_cursor(mouse.x, mouse.y);

            /* 4. Single VBlank-synced blit for the combined dirty box */
            gfx_present_rect(min_x, min_y, max_x - min_x, max_y - min_y);

            prev_x = mouse.x;
            prev_y = mouse.y;
        }

        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q') {
                break;
            }
        }
    }

    gfx_restore_console(saved_w, saved_tc);
}
#endif