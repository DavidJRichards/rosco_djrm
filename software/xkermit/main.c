#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>
#include "xtui_rom_api.h"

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
    const xtui_rom_api_t *rom = xtui_rom_get_api();
    if (!rom) {
        mcPrint("ERROR: XTUI ROM (0x00E70000) not found.\r\n");
        mcPrint("Flash XTUI_R.BIN to 0x00E70000 with FLASHMEM.BIN first.\r\n");
        return 1;
    }

    if (!SD_check_support() || !SD_FAT_initialize()) {
        mcPrint("ERROR: SD card initialization failed.\r\n");
        return 1;
    }

    while (true) {
        mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
        mcPrint("rosco_m68k E-Kermit File Transfer (XTUI ROM API v1.0)\r\n");
        mcPrint("=====================================================\r\n");
        mcPrint("  [G] Get (Receive file from host -> SD card)\r\n");
        mcPrint("  [S] Send (Transmit file from SD card -> host)\r\n");
        mcPrint("  [Q] Quit\r\n\r\n");
        mcPrint("Select [G/S/Q]: ");

        char ch = (char)mcInputchar();
        mcPrintchar(ch);
        mcPrint("\r\n");

        if (ch == 'q' || ch == 'Q' || ch == 0x1B) {
            break;
        } else if (ch == 'g' || ch == 'G') {
                mcPrint("Destination folder (default /): ");
                char dir[64];
                read_line(dir, sizeof(dir));
                if (dir[0] == '\0') {
                    strcpy(dir, "/");
                } else if (dir[0] != '/') {
                    char tmp[64];
                    snprintf(tmp, sizeof(tmp), "/%s", dir);
                    strcpy(dir, tmp);
                }
            rom->tui_init();
            (void)rom->kermit_get(dir);
            rom->tui_shutdown();
            mcPrint("Press any key...\r\n");
            (void)mcInputchar();
        } else if (ch == 's' || ch == 'S') {
            mcPrint("Source filename on SD (e.g. /FORTH.SCR): ");
            char path[96];
            read_line(path, sizeof(path));
            if (path[0] == '\0') continue;

            if (path[0] != '/') {
                char tmp[96];
                snprintf(tmp, sizeof(tmp), "/%s", path);
                strcpy(path, tmp);
            }

            FILE *f = fl_fopen(path, "rb");
            if (!f) f = fl_fopen(path + 1, "rb");
            if (!f) {
                mcPrint("File not found on SD card.\r\nPress any key...\r\n");
                (void)mcInputchar();
                continue;
            }
            fl_fseek(f, 0L, SEEK_END);
            uint32_t fsize = (uint32_t)fl_ftell(f);
            fl_fclose(f);

            const char *base = strrchr(path, '/');
            base = base ? (base + 1) : path;

            rom->tui_init();
            (void)rom->kermit_send(path, base, 0, fsize);
            rom->tui_shutdown();
            mcPrint("Press any key...\r\n");
            (void)mcInputchar();
        }
    }

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
    return 0;
}
