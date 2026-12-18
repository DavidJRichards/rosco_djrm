#ifndef XCLOCK_GFX_H
#define XCLOCK_GFX_H

#include <stdint.h>
#include <stdbool.h>

#define GFX_W 320
#define GFX_H 240

enum {
    COL_BLACK   = 0,
    COL_NAVY    = 1,
    COL_DKGREEN = 2,
    COL_TEAL    = 3,
    COL_MAROON  = 4,
    COL_PURPLE  = 5,
    COL_OLIVE   = 6,
    COL_SILVER  = 7,
    COL_GRAY    = 8,
    COL_BLUE    = 9,
    COL_GREEN   = 10,
    COL_CYAN    = 11,
    COL_RED     = 12,
    COL_MAGENTA = 13,
    COL_YELLOW  = 14,
    COL_WHITE   = 15
};

void gfx_init_320x240_4bpp(uint16_t *saved_width, uint16_t *saved_tile_ctrl);
void gfx_restore_console(uint16_t saved_width, uint16_t saved_tile_ctrl);
void gfx_clear(uint8_t col);
void gfx_pset(int x, int y, uint8_t col);
void gfx_line(int x0, int y0, int x1, int y1, uint8_t col);
void gfx_thick_line(int x0, int y0, int x1, int y1, uint8_t col);
void gfx_circle(int cx, int cy, int r, uint8_t col);
void gfx_fill_circle(int cx, int cy, int r, uint8_t col);
void gfx_fill_rect(int x, int y, int w, int h, uint8_t col);
void gfx_draw_rect(int x, int y, int w, int h, uint8_t col);
void gfx_draw_char_5x7(int x, int y, char ch, uint8_t fg, uint8_t bg, int scale);
void gfx_draw_str_5x7(int x, int y, const char *s, uint8_t fg, uint8_t bg, int scale);
void gfx_present(void);
void gfx_save_background(void);
void gfx_restore_rect(int x, int y, int w, int h);
void gfx_present_rect(int x, int y, int w, int h);
void gfx_save_rect(int x, int y, int w, int h);

#endif
