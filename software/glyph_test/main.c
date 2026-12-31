#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include "xosera_m68k_api.h"

/* Custom 8x16 glyph bitmaps (16 rows x 8 pixels per glyph) */
enum {
    GLYPH_TL_S = 0xF0, /* ┌ */
    GLYPH_TR_S = 0xF1, /* ┐ */
    GLYPH_BL_S = 0xF2, /* └ */
    GLYPH_BR_S = 0xF3, /* ┘ */
    GLYPH_HZ_S = 0xF4, /* ─ */
    GLYPH_VT_S = 0xF5, /* │ */
    GLYPH_HZ_D = 0xF6, /* ═ */
    GLYPH_VT_D = 0xF7  /* ║ */
};

static const uint8_t box_glyphs[8][16] = {
    /* 0xF0: ┌ (single top-left) */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
    /* 0xF1: ┐ (single top-right) */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08},
    /* 0xF2: └ (single bottom-left) */
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF3: ┘ (single bottom-right) */
    {0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF4: ─ (single horizontal) */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF5: │ (single vertical) */
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10},
    /* 0xF6: ═ (double horizontal) */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0xF7: ║ (double vertical) */
    {0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28, 0x28}};

static uint16_t saved_tile_words[8][8];

static void upload_custom_glyphs(void) {
    xv_prep();
    for (uint16_t g = 0; g < 8; g++) {
        uint16_t addr = (uint16_t)(XR_TILE_ADDR + ((0xF0U + g) * 8U));
        xmem_getw_next_addr(addr);
        for (uint16_t w = 0; w < 8; w++) {
            saved_tile_words[g][w] = xmem_getw_next();
        }
        xmem_setw_next_addr(addr);
        for (uint16_t w = 0; w < 8; w++) {
            uint16_t word = (uint16_t)(((uint16_t)box_glyphs[g][w * 2U] << 8) | (uint16_t)box_glyphs[g][w * 2U + 1U]);
            xmem_setw_next(word);
        }
    }
}

static void restore_custom_glyphs(void) {
    xv_prep();
    for (uint16_t g = 0; g < 8; g++) {
        uint16_t addr = (uint16_t)(XR_TILE_ADDR + ((0xF0U + g) * 8U));
        xmem_setw_next_addr(addr);
        for (uint16_t w = 0; w < 8; w++) {
            xmem_setw_next(saved_tile_words[g][w]);
        }
    }
}

static void draw_custom_box(int x, int y, int w, int h) {
    char line[84];
    line[0] = (char)GLYPH_TL_S;
    for (int i = 1; i < w - 1; i++)
        line[i] = (char)GLYPH_HZ_S;
    line[w - 1] = (char)GLYPH_TR_S;
    line[w] = '\0';
    printf("\x1b[%d;%dH", y, x);
    mcPrint(line);

    for (int r = 1; r < h - 1; r++) {
        char side[2] = {(char)GLYPH_VT_S, '\0'};
        printf("\x1b[%d;%dH", y + r, x);
        mcPrint(side);
        printf("\x1b[%d;%dH", y + r, x + w - 1);
        mcPrint(side);
    }

    line[0] = (char)GLYPH_BL_S;
    for (int i = 1; i < w - 1; i++)
        line[i] = (char)GLYPH_HZ_S;
    line[w - 1] = (char)GLYPH_BR_S;
    line[w] = '\0';
    printf("\x1b[%d;%dH", y + h - 1, x);
    mcPrint(line);
}

int kmain(void) {
    printf("\x1b(\x1b[0m\x1b[2J\x1b[H");
    upload_custom_glyphs();

    draw_custom_box(4, 3, 36, 10);
    printf("\x1b[5;6H30-Row Custom 8x16 Box Glyphs!");
    printf("\x1b[7;6HSlots 0xF0..0xF7 in XR_TILE_ADDR");
    printf("\x1b[15;4HPress any key to restore font and exit...");

    (void)mcReadchar();
    restore_custom_glyphs();
    printf("\x1b[0m\x1b[2J\x1b[H");
    return 0;
}
