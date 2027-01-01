#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"
#include "../common/edit/xedit_core.h"
#include "../common/edit/forth_scr_edit.h"
#include "../common/rosco_args.h"
#include "xtui_rom_api.h"

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

static void detect_screen_size(int *cols, int *rows) {
    *cols = 80;
    *rows = 30;
    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR == 0) {
        return;
    }
    xv_prep();
    uint16_t vw = xreg_getw(VID_RIGHT);
    uint16_t tc = xreg_getw(PA_TILE_CTRL);
    uint16_t th = (uint16_t)((tc & 0x000FU) + 1U);
    *cols = (vw >= 800U) ? 106 : 80;
    *rows = (th <= 8U) ? 60 : 30;
}

static bool has_scr_ext(const char *path) {
    size_t n = strlen(path);
    if (n < 4) return false;
    return (toupper((unsigned char)path[n - 4]) == '.' && toupper((unsigned char)path[n - 3]) == 'S' &&
            toupper((unsigned char)path[n - 2]) == 'C' && toupper((unsigned char)path[n - 1]) == 'R');
}

static void read_line(char *buf, size_t max_len) {
    size_t n = 0;
    while (true) {
        char c = (char)mcInputchar();
        if (c == '\r' || c == '\n') {
            mcPrint("\r\n");
            break;
        } else if ((c == 0x08 || c == 0x7F) && n > 0) {
            n--;
            mcPrint("\x08 \x08");
        } else if (c >= 32 && c < 127 && n + 1 < max_len) {
            buf[n++] = c;
            mcPrintchar(c);
        }
    }
    buf[n] = '\0';
}

int kmain(void) {
    int argc = 0;
    char **argv = NULL;
    char path[96] = "";
    char scr_arg[16] = "";
    if (rosco_get_args(&argc, &argv) && argc >= 2 && argv[1][0] != '\0') {
        strncpy(path, argv[1], sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
        if (argc >= 3 && argv[2][0] != '\0') {
            strncpy(scr_arg, argv[2], sizeof(scr_arg) - 1);
            scr_arg[sizeof(scr_arg) - 1] = '\0';
        }
    }

    if (!SD_check_support() || !SD_FAT_initialize()) {
        mcPrint("ERROR: SD card initialization failed.\r\n");
        return 1;
    }

    int cols = 80, rows = 30;
    detect_screen_size(&cols, &rows);

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
    mcPrint("rosco_m68k Multi-Purpose Editor (Text & FORTH .SCR)\r\n");
    mcPrint("====================================================\r\n");

    if (path[0] != '\0') {
        mcPrint("Opening: ");
        mcPrint(path);
        mcPrint("\r\n");
    } else {
        mcPrint("File path (default /FORTH.SCR): ");
        read_line(path, sizeof(path));
    }

    if (path[0] == '\0') {
        strcpy(path, "/FORTH.SCR");
    } else if (path[0] != '/') {
        char tmp[96];
        snprintf(tmp, sizeof(tmp), "/%s", path);
        strcpy(path, tmp);
    }

    if (has_scr_ext(path)) {
        uint16_t scr = 1U;
        if (scr_arg[0] != '\0') {
            scr = (uint16_t)atoi(scr_arg);
        } else {
            mcPrint("FORTH Screen # (default 1): ");
            char num_str[16];
            read_line(num_str, sizeof(num_str));
            scr = (num_str[0] != '\0') ? (uint16_t)atoi(num_str) : 1U;
        }
        forth_screen_editor_file(path, scr);
    } else {
        (void)xedit_text_file(path, cols, rows);
    }

    return 0;
}
