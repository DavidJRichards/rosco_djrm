#include "forth_scr_edit.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>

static bool scr_sd_ready = false;

static bool scr_ensure_sd(void) {
    if (!scr_sd_ready) {
        scr_sd_ready = (SD_check_support() && SD_FAT_initialize());
    }
    return scr_sd_ready;
}

static void scr_byte_memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return;
    if (d < s) {
        for (size_t i = 0; i < n; i++)
            d[i] = s[i];
    } else {
        for (size_t i = n; i > 0; i--)
            d[i - 1] = s[i - 1];
    }
}

void forth_rw_block_file(const char *scr_path, uint8_t *addr, uint16_t blk, uint16_t is_read) {
    const char *path = (scr_path && scr_path[0]) ? scr_path : "/FORTH.SCR";

    if (!scr_ensure_sd()) {
        if (is_read) memset(addr, ' ', FORTH_SCR_BLOCK_BYTES);
        return;
    }

    uint8_t disk_blk[FORTH_SCR_FILE_STRIDE];
    long offset = (long)blk * (long)FORTH_SCR_FILE_STRIDE;

    FILE *f = fl_fopen(path, "r+b");
    if (!f && path[0] == '/') f = fl_fopen(path + 1, "r+b");
    if (!f && !is_read) {
        f = fl_fopen(path, "w+b");
        if (!f && path[0] == '/') f = fl_fopen(path + 1, "w+b");
    }
    if (!f) {
        if (is_read) memset(addr, ' ', FORTH_SCR_BLOCK_BYTES);
        return;
    }

    fl_fseek(f, 0L, SEEK_END);
    long fsz = fl_ftell(f);

    if (is_read) {
        memset(addr, ' ', FORTH_SCR_BLOCK_BYTES);
        if (offset + (long)FORTH_SCR_FILE_STRIDE <= fsz) {
            fl_fseek(f, offset, SEEK_SET);
            if (fl_fread(disk_blk, 1, FORTH_SCR_FILE_STRIDE, f) == (int)FORTH_SCR_FILE_STRIDE) {
                for (int r = 0; r < FORTH_SCR_LINES; r++) {
                    memcpy(addr + (r * FORTH_SCR_COLS), disk_blk + (r * 65), FORTH_SCR_COLS);
                }
            }
        }
        fl_fclose(f);
        return;
    }

    /* Extend file with space-padded 1040-byte screens if writing beyond current EOF */
    if (fsz < offset) {
        memset(disk_blk, ' ', FORTH_SCR_FILE_STRIDE);
        for (int r = 0; r < FORTH_SCR_LINES; r++)
            disk_blk[r * 65 + 64] = '\n';
        fl_fseek(f, fsz, SEEK_SET);
        while (fsz < offset) {
            fl_fwrite(disk_blk, 1, FORTH_SCR_FILE_STRIDE, f);
            fsz += (long)FORTH_SCR_FILE_STRIDE;
        }
    }

    for (int r = 0; r < FORTH_SCR_LINES; r++) {
        for (int c = 0; c < FORTH_SCR_COLS; c++) {
            uint8_t ch = addr[r * FORTH_SCR_COLS + c];
            disk_blk[r * 65 + c] = (ch >= 32U && ch < 127U) ? ch : ' ';
        }
        disk_blk[r * 65 + 64] = '\n';
    }

    fl_fseek(f, offset, SEEK_SET);
    fl_fwrite(disk_blk, 1, FORTH_SCR_FILE_STRIDE, f);
    fl_fclose(f);
}

static uint8_t scr_read_key(void) {
    uint8_t ch = (uint8_t)mcInputchar();
    if (ch != 0x1B) return ch;
    for (int w = 0; w < 20 && !mcCheckInput(); w++)
        mcBusywait(500);
    if (!mcCheckInput()) return 0x1B; /* Plain Esc */
    uint8_t b1 = (uint8_t)mcInputchar();
    if (b1 == '[') {
        for (int w = 0; w < 20 && !mcCheckInput(); w++)
            mcBusywait(500);
        if (mcCheckInput()) {
            uint8_t b2 = (uint8_t)mcInputchar();
            if (b2 == 'A') return 0x81; /* Up */
            if (b2 == 'B') return 0x82; /* Down */
            if (b2 == 'C') return 0x83; /* Right */
            if (b2 == 'D') return 0x84; /* Left */
            if (b2 == 'H') return 0x85; /* Home */
            if (b2 == 'F') return 0x86; /* End */
            if (b2 >= '1' && b2 <= '6') {
                for (int w = 0; w < 20 && !mcCheckInput(); w++)
                    mcBusywait(500);
                if (mcCheckInput()) (void)mcInputchar(); /* Consume '~' */
                if (b2 == '1') return 0x85;              /* Home */
                if (b2 == '3') return 0x87;              /* Forward Delete */
                if (b2 == '4') return 0x86;              /* End */
                if (b2 == '5') return 0x88;              /* PgUp (prev screen) */
                if (b2 == '6') return 0x89;              /* PgDn (next screen) */
            }
        }
    }
    return 0;
}

static void scr_load_grid(const char *path, uint16_t scr_num, char grid[FORTH_SCR_LINES][FORTH_SCR_COLS]) {
    uint8_t raw[FORTH_SCR_BLOCK_BYTES];
    forth_rw_block_file(path, raw, scr_num, 1);
    for (int r = 0; r < FORTH_SCR_LINES; r++) {
        for (int c = 0; c < FORTH_SCR_COLS; c++) {
            uint8_t ch = raw[r * FORTH_SCR_COLS + c];
            grid[r][c] = (ch >= 32U && ch < 127U) ? (char)ch : ' ';
        }
    }
}

static void scr_save_grid(const char *path, uint16_t scr_num, char grid[FORTH_SCR_LINES][FORTH_SCR_COLS]) {
    uint8_t raw[FORTH_SCR_BLOCK_BYTES];
    for (int r = 0; r < FORTH_SCR_LINES; r++) {
        memcpy(raw + r * FORTH_SCR_COLS, grid[r], FORTH_SCR_COLS);
    }
    forth_rw_block_file(path, raw, scr_num, 0);
}

void forth_screen_editor_file(const char *scr_path, uint16_t scr_num) {
    const char *path = (scr_path && scr_path[0]) ? scr_path : "/FORTH.SCR";
    char grid[FORTH_SCR_LINES][FORTH_SCR_COLS];

    scr_load_grid(path, scr_num, grid);

    int cur_r = 0, cur_c = 0;
    bool modified = false;
    bool ins_mode = true;

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");

    while (true) {
        char buf[160];

        /* Top cyan bar with yellow keycaps */
        snprintf(buf, sizeof(buf),
                 "\x1b[1;1H\x1b[0;30;46m FORTH Screen Editor (%s)  \x1b[1;33;46mCtrl+S\x1b[0;30;46m:Save  "
                 "\x1b[1;33;46mPgUp/Dn\x1b[0;30;46m:Scr  \x1b[1;33;46mCtrl+K\x1b[0;30;46m:ClrLn  "
                 "\x1b[1;33;46mEsc\x1b[0;30;46m:Exit   \x1b[0m",
                 path);
        mcPrint(buf);

        /* Screen box header */
        snprintf(buf, sizeof(buf),
                 "\x1b[3;4H\x1b[1;33;40m+--- SCR #%u (%s) ------------------------------------------------+\x1b[0m",
                 (unsigned)scr_num, modified ? "MODIFIED" : "Saved");
        mcPrint(buf);

        for (int r = 0; r < FORTH_SCR_LINES; r++) {
            snprintf(buf, sizeof(buf), "\x1b[%d;2H\x1b[0;36;40m%2d\x1b[1;33;40m|\x1b[0;37;40m", r + 4, r);
            mcPrint(buf);
            for (int c = 0; c < FORTH_SCR_COLS; c++) {
                if (r == cur_r && c == cur_c) {
                    snprintf(buf, sizeof(buf), "\x1b[0;30;42m%c\x1b[0;37;40m", grid[r][c]);
                    mcPrint(buf);
                } else {
                    mcPrintchar(grid[r][c]);
                }
            }
            mcPrint("\x1b[1;33;40m|\x1b[0m");
        }

        mcPrint("\x1b[20;4H\x1b[1;33;40m+----------------------------------------------------------------+\x1b[0m");

        /* Bottom cyan status bar */
        snprintf(buf, sizeof(buf),
                 "\x1b[22;1H\x1b[0;30;46m SCR:%u  Line:%02d  Col:%02d  Mode:%s  "
                 "\x1b[1;33;46mCtrl+I\x1b[0;30;46m:Ins/Ovr  Arrows/Home/End/BS/Del       \x1b[0m",
                 (unsigned)scr_num, cur_r, cur_c, ins_mode ? "INS" : "OVR");
        mcPrint(buf);

        uint8_t k = scr_read_key();
        if (k == 0x1B) { /* Esc */
            if (modified) {
                mcPrint("\x1b[24;4H\x1b[1;33;40mSave changes to SD card before exit? (Y/N): \x1b[0m");
                char ans = (char)mcInputchar();
                if (ans == 'y' || ans == 'Y') {
                    scr_save_grid(path, scr_num, grid);
                }
            }
            break;
        } else if (k == 0x13) { /* Ctrl+S */
            scr_save_grid(path, scr_num, grid);
            modified = false;
        } else if (k == 0x09) { /* Tab / Ctrl+I toggles Insert/Overwrite */
            ins_mode = !ins_mode;
        } else if (k == 0x0B) { /* Ctrl+K clears current line */
            memset(grid[cur_r], ' ', FORTH_SCR_COLS);
            cur_c = 0;
            modified = true;
        } else if (k == 0x88 || k == 0x89) { /* PgUp / PgDn switch screen */
            if (modified) {
                mcPrint("\x1b[24;4H\x1b[1;33;40mSave screen before switching? (Y/N): \x1b[0m");
                char ans = (char)mcInputchar();
                if (ans == 'y' || ans == 'Y') scr_save_grid(path, scr_num, grid);
                mcPrint("\x1b[24;1H\x1b[2K");
            }
            if (k == 0x88 && scr_num > 0)
                scr_num--;
            else if (k == 0x89)
                scr_num++;
            scr_load_grid(path, scr_num, grid);
            cur_r = 0;
            cur_c = 0;
            modified = false;
        } else if (k == 0x81) { /* Up */
            if (cur_r > 0) cur_r--;
        } else if (k == 0x82) { /* Down */
            if (cur_r < FORTH_SCR_LINES - 1) cur_r++;
        } else if (k == 0x83) { /* Right */
            if (cur_c < FORTH_SCR_COLS - 1)
                cur_c++;
            else if (cur_r < FORTH_SCR_LINES - 1) {
                cur_r++;
                cur_c = 0;
            }
        } else if (k == 0x84) { /* Left */
            if (cur_c > 0)
                cur_c--;
            else if (cur_r > 0) {
                cur_r--;
                cur_c = FORTH_SCR_COLS - 1;
            }
        } else if (k == 0x85) { /* Home */
            cur_c = 0;
        } else if (k == 0x86) { /* End */
            int last = FORTH_SCR_COLS - 1;
            while (last > 0 && grid[cur_r][last] == ' ')
                last--;
            cur_c = (grid[cur_r][last] == ' ') ? 0 : (last < FORTH_SCR_COLS - 1 ? last + 1 : last);
        } else if (k == '\r' || k == '\n') {
            if (cur_r < FORTH_SCR_LINES - 1) {
                cur_r++;
                cur_c = 0;
            }
        } else if (k == 0x08 || k == 0x7F) { /* Backspace / Rubout */
            if (cur_c > 0) {
                cur_c--;
                scr_byte_memmove(&grid[cur_r][cur_c], &grid[cur_r][cur_c + 1], (size_t)(FORTH_SCR_COLS - 1 - cur_c));
                grid[cur_r][FORTH_SCR_COLS - 1] = ' ';
                modified = true;
            }
        } else if (k == 0x87) { /* Forward Delete */
            scr_byte_memmove(&grid[cur_r][cur_c], &grid[cur_r][cur_c + 1], (size_t)(FORTH_SCR_COLS - 1 - cur_c));
            grid[cur_r][FORTH_SCR_COLS - 1] = ' ';
            modified = true;
        } else if (k >= 32 && k < 127) {
            if (ins_mode && cur_c < FORTH_SCR_COLS - 1) {
                scr_byte_memmove(&grid[cur_r][cur_c + 1], &grid[cur_r][cur_c], (size_t)(FORTH_SCR_COLS - 1 - cur_c));
            }
            grid[cur_r][cur_c] = (char)k;
            modified = true;
            if (cur_c < FORTH_SCR_COLS - 1)
                cur_c++;
            else if (cur_r < FORTH_SCR_LINES - 1) {
                cur_r++;
                cur_c = 0;
            }
        }
    }

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
}
