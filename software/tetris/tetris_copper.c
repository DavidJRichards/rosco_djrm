#include "tetris_copper.h"
#include "xosera_m68k_api.h"

/* 16-step ARGB4444 backdrop gradients per level theme (top -> bottom) */
static const uint16_t THEMES[4][16] = {/* Theme 0: Deep Midnight -> Electric Blue */
                                       {0xF002, 0xF003, 0xF004, 0xF015, 0xF016, 0xF027, 0xF128, 0xF139, 0xF23A, 0xF24B,
                                        0xF34B, 0xF35C, 0xF24A, 0xF138, 0xF126, 0xF014},
                                       /* Theme 1: Twilight Violet -> Magenta Horizon */
                                       {0xF102, 0xF203, 0xF304, 0xF405, 0xF516, 0xF617, 0xF728, 0xF829, 0xF939, 0xFA38,
                                        0xFB47, 0xFC56, 0xFA45, 0xF834, 0xF523, 0xF312},
                                       /* Theme 2: Emerald Abyss -> Teal Glow */
                                       {0xF011, 0xF022, 0xF032, 0xF043, 0xF054, 0xF164, 0xF175, 0xF286, 0xF297, 0xF3A7,
                                        0xF3B8, 0xF4C8, 0xF3A7, 0xF285, 0xF153, 0xF032},
                                       /* Theme 3: Crimson Nebula -> Amber Core */
                                       {0xF200, 0xF300, 0xF401, 0xF511, 0xF611, 0xF721, 0xF831, 0xF941, 0xFA52, 0xFB62,
                                        0xFC72, 0xFD83, 0xFB62, 0xF941, 0xF621, 0xF410}};

static uint16_t saved_col1 = 0xF008;

static void upload_copper_list(uint8_t theme_idx, int flash_y0, int flash_y1, uint16_t flash_col) {
    xv_prep();
    const uint16_t *grad = THEMES[theme_idx & 3U];
    const uint16_t target_color_reg = (uint16_t)((XR_COLOR_A_ADDR + 1U) & 0xCFFFU);

    xmem_setw_next_addr(XR_COPPER_ADDR);

    bool bar_drawn = false;

    /* 16 gradient bands across 480 physical scanlines (30 lines per band) */
    for (int band = 0; band < 16; band++) {
        uint16_t scanline = (uint16_t)(band * 30);
        uint16_t next_line = (uint16_t)((band + 1) * 30);
        uint16_t col = grad[band];

        xmem_setw_next(COP_VPOS(scanline));
        xmem_setw_next(target_color_reg);
        xmem_setw_next(col);

        /* Inject a sharp horizontal raster bar across the exact cleared row(s) */
        if (!bar_drawn && flash_y0 >= (int)scanline && flash_y0 < (int)next_line) {
            xmem_setw_next(COP_VPOS((uint16_t)flash_y0));
            xmem_setw_next(target_color_reg);
            xmem_setw_next(flash_col);

            xmem_setw_next(COP_VPOS((uint16_t)flash_y1));
            xmem_setw_next(target_color_reg);
            xmem_setw_next(col);
            bar_drawn = true;
        }
    }

    xmem_setw_next(COP_END());
}

void copper_init(void) {
    xv_prep();
    saved_col1 = xmem_getw(XR_COLOR_A_ADDR + 1);
    upload_copper_list(0, -1, -1, 0);
    xreg_setw(COPP_CTRL, 0x8000); /* Enable Copper */
}

void copper_update(uint8_t level, int flash_row, uint8_t flash_timer) {
    uint8_t theme = (uint8_t)((level - 1U) & 3U);

    if (flash_timer > 0 && flash_row >= 0) {
        int phys_y0 = (20 + flash_row * 10) * 2 - 2;
        int phys_y1 = phys_y0 + 24;
        if (phys_y1 > 478) phys_y1 = 478;
        uint16_t flash_col = (flash_timer & 2U) ? 0xFFFF : 0xFFF0;
        upload_copper_list(theme, phys_y0, phys_y1, flash_col);
    } else {
        upload_copper_list(theme, -1, -1, 0);
    }
}

void copper_shutdown(void) {
    xv_prep();
    xreg_setw(COPP_CTRL, 0x0000); /* Disable Copper */
    xmem_setw(XR_COLOR_A_ADDR + 1, saved_col1);
}
