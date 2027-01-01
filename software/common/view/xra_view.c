#include "xra_view.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"

typedef struct {
    char magic[4];   /* "XRAW" */
    uint16_t width;  /* 320 or 424 */
    uint16_t height; /* 240 */
    uint8_t reserved[8];
} xraw_header_t;

static uint16_t xra_palette[256];
static uint16_t xra_chunk[4096]; /* 8 KB streaming buffer */

static const uint16_t xra_ansi_colors[16] = {0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
                                             0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff};

void xra_restore_text_console(uint16_t orig_width, uint16_t orig_tile_ctrl) {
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

    /* Restore Playfield A to 1-bpp text mode */
    xreg_setw(PA_GFX_CTRL, 0x0000);
    xreg_setw(PA_TILE_CTRL, orig_tile_ctrl ? orig_tile_ctrl : 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, xosera_vid_width() / 8);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    /* Blank Playfield B */
    xreg_setw(PB_GFX_CTRL, 0x0080);

    /* Restore standard 16-color ANSI palette */
    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++) {
        xmem_setw_next(xra_ansi_colors[i]);
    }

    while (mcCheckchar()) {
        (void)mcReadchar();
    }
    printf("\033c");
    if ((orig_tile_ctrl & 0x000FU) == 0x0007U) {
        printf("\033)\033[2J\033[H"); /* Restore 8x8 60-row terminal state */
    }
}

xra_view_status_t xra_view_file(const char *full_path) {
    xv_prep();

    FILE *f = fl_fopen(full_path, "rb");
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, "rb");
    }
    if (!f) {
        return XRA_VIEW_ERR_OPEN;
    }

    xraw_header_t hdr;
    if (fl_fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || hdr.magic[0] != 'X' || hdr.magic[1] != 'R' ||
        hdr.magic[2] != 'A' || hdr.magic[3] != 'W' || (hdr.width != 320 && hdr.width != 424) || hdr.height != 240) {
        fl_fclose(f);
        return XRA_VIEW_ERR_HEADER;
    }

    fl_fread(xra_palette, 1, 512, f);

    uint16_t orig_width = xosera_vid_width();
    uint16_t orig_tile_ctrl = xreg_getw(PA_TILE_CTRL);

    uint16_t target_w = (hdr.width == 424) ? 848 : 640;
    if (xosera_vid_width() != target_w) {
        uint8_t cfg = (hdr.width == 424) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
        if (!xosera_init(cfg)) {
            fl_fclose(f);
            return XRA_VIEW_ERR_MODE;
        }
    }

    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(PA_GFX_CTRL, 0x0080);
    xreg_setw(PB_GFX_CTRL, 0x0080);
    xreg_setw(VID_CTRL, 0x0000);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, xosera_vid_width());

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 256; i++) {
        xmem_setw_next(xra_palette[i]);
    }

    xm_setbl(SYS_CTRL, 0x0F);
    uint32_t bytes_remaining = (uint32_t)hdr.width * hdr.height;
    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);
    while (bytes_remaining > 0) {
        size_t to_read = (bytes_remaining > 8192U) ? 8192U : bytes_remaining;
        size_t bytes_got = fl_fread(xra_chunk, 1, to_read, f);
        if (bytes_got == 0) break;
        size_t words_got = bytes_got >> 1;
        for (size_t i = 0; i < words_got; i++) {
            xm_setw(DATA, xra_chunk[i]);
        }
        bytes_remaining -= (uint32_t)bytes_got;
    }
    fl_fclose(f);

    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, hdr.width / 2);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    xwait_vblank();
    xreg_setw(PA_GFX_CTRL, 0x0065);

    (void)mcInputchar();
    xra_restore_text_console(orig_width, orig_tile_ctrl);
    return XRA_VIEW_OK;
}
