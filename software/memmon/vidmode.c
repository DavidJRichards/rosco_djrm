#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "easy68k/easy68k.h"
#include "term.h"
#include "vidmode.h"
#include "xosera_m68k_api.h"

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

static void apply_mode(char mode) {
    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR == 0) {
        e68Println("Xosera video hardware not detected (serial-only mode).");
        return;
    }

    xv_prep();

    bool wide = (mode == '2' || mode == '4');
    bool dense = (mode == '3' || mode == '4');

    uint8_t target_cfg = wide ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
    uint16_t target_w = wide ? 848 : 640;

    if (xosera_vid_width() != target_w) {
        xosera_init(target_cfg);
    }

    xwait_not_vblank();
    xwait_vblank();

    uint16_t actual_w = xosera_vid_width();
    xreg_setw(VID_CTRL, 0x0008);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, actual_w);
    xreg_setw(PA_LINE_LEN, actual_w / 8);

    e68Print("\033c");
    if (dense) {
        e68Print("\033)\033[2J\033[H");
    } else {
        e68Print("\033(\033[2J\033[H");
    }
}

void cmd_mode(char *args) {
    while (*args == ' ' || *args == '\t')
        args++;

    char choice = *args;
    if (choice >= '1' && choice <= '4') {
        apply_mode(choice);
        return;
    }

    e68Println("Select Xosera Display Mode:");
    e68Println("  [1] 80x30  (640x480 4:3, 8x16 font)");
    e68Println("  [2] 106x30 (848x480 Widescreen, 8x16 font)");
    e68Println("  [3] 80x60  (640x480 4:3, 8x8 compact font)");
    e68Println("  [4] 106x60 (848x480 Widescreen, 8x8 compact font)");
    e68Print("Choice [1-4] (Enter/Q to cancel): ");

    char c = (char)mcReadchar();
    e68Println("");
    if (c >= '1' && c <= '4') {
        apply_mode(c);
    }
}
