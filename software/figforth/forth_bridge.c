#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"

#define SCR_FILE_PATH   "/FORTH.SCR"
#define SCR_LINES       16
#define SCR_COLS        64
#define SCR_BLOCK_BYTES 1024U
#define SCR_FILE_STRIDE 1040U  /* 16 lines * (64 ASCII chars + '\n') */

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

static bool sd_ready = false;
static char active_scr_file[64] = SCR_FILE_PATH;

/* Plain .FTH text file stream state for INCLUDE */
static FILE *inc_file = NULL;

static void byte_memmove(void *dst, const void *src, size_t n) {
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
}

static bool ensure_sd(void) {
    if (!sd_ready) {
        sd_ready = (SD_check_support() && SD_FAT_initialize());
    }
    return sd_ready;
}

void forth_c_init(void) {
    (void)ensure_sd();
    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
}

void forth_bye(void) {
    if (inc_file) {
        fl_fclose(inc_file);
        inc_file = NULL;
    }
    printf("\033[0m\033[?25h\r\nReturning to monitor/shell...\r\n");
    void (*prog_exit)(void) = *(void (**)(void))0x00000490UL;
    prog_exit();
}

/* Read or write one 1024-byte fig-FORTH screen block from padded 1040-byte/screen FAT32 file */
void forth_rw_block(uint8_t *addr, uint16_t blk, uint16_t is_read) {
    if (!ensure_sd()) {
        if (is_read) memset(addr, ' ', SCR_BLOCK_BYTES);
        return;
    }

    uint8_t disk_blk[SCR_FILE_STRIDE];
    long offset = (long)blk * (long)SCR_FILE_STRIDE;

    FILE *f = fl_fopen(active_scr_file, "r+b");
    if (!f && active_scr_file[0] == '/') {
        f = fl_fopen(active_scr_file + 1, "r+b");
    }
    if (!f) {
        f = fl_fopen(active_scr_file, "w+b");
        if (!f && active_scr_file[0] == '/') {
            f = fl_fopen(active_scr_file + 1, "w+b");
        }
    }
    if (!f) {
        if (is_read) memset(addr, ' ', SCR_BLOCK_BYTES);
        return;
    }

    fl_fseek(f, 0L, SEEK_END);
    long fsz = fl_ftell(f);

    if (is_read) {
        memset(addr, ' ', SCR_BLOCK_BYTES);
        if (offset + (long)SCR_FILE_STRIDE <= fsz) {
            fl_fseek(f, offset, SEEK_SET);
            if (fl_fread(disk_blk, 1, SCR_FILE_STRIDE, f) == (int)SCR_FILE_STRIDE) {
                for (int r = 0; r < SCR_LINES; r++) {
                    memcpy(addr + (r * SCR_COLS), disk_blk + (r * 65), SCR_COLS);
                }
            }
        }
        fl_fclose(f);
        return;
    }

    /* Extend file with blank padded screens if writing beyond current EOF */
    if (fsz < offset) {
        memset(disk_blk, ' ', SCR_FILE_STRIDE);
        for (int r = 0; r < SCR_LINES; r++) disk_blk[r * 65 + 64] = '\n';
        fl_fseek(f, fsz, SEEK_SET);
        while (fsz < offset) {
            fl_fwrite(disk_blk, 1, SCR_FILE_STRIDE, f);
            fsz += (long)SCR_FILE_STRIDE;
        }
    }

    for (int r = 0; r < SCR_LINES; r++) {
        for (int c = 0; c < SCR_COLS; c++) {
            uint8_t ch = addr[r * SCR_COLS + c];
            disk_blk[r * 65 + c] = (ch >= 32U && ch < 127U) ? ch : ' ';
        }
        disk_blk[r * 65 + 64] = '\n';
    }

    fl_fseek(f, offset, SEEK_SET);
    fl_fwrite(disk_blk, 1, SCR_FILE_STRIDE, f);
    fl_fclose(f);
}

/* Open a plain text .FTH file (counted FORTH string at cstr) for INCLUDE streaming */
void forth_include_open(const uint8_t *counted_name) {
    if (inc_file) {
        fl_fclose(inc_file);
        inc_file = NULL;
    }
    if (!ensure_sd()) return;

    uint8_t nlen = counted_name[0];
    if (nlen == 0 || nlen > 60) return;

    char fname[64];
    fname[0] = '/';
    memcpy(fname + 1, counted_name + 1, nlen);
    fname[nlen + 1] = '\0';

    inc_file = fl_fopen(fname, "rb");
    if (!inc_file) {
        inc_file = fl_fopen(fname + 1, "rb");
    }
    if (!inc_file) {
        printf("\r\nCannot open %s\r\n", fname);
    }
}

/* Returns next character from included .FTH file (or -1 when EOF / inactive) */
int16_t forth_include_getchar(void) {
    if (!inc_file) return -1;
    uint8_t ch = 0;
    while (fl_fread(&ch, 1, 1, inc_file) == 1) {
        if (ch == '\n') continue;
        if (ch == '\r') return 0x0D;
        if (ch == '\t') return ' ';
        return (int16_t)ch;
    }
    fl_fclose(inc_file);
    inc_file = NULL;
    return 0x0D;
}

static uint8_t read_edit_key(void) {
    uint8_t ch = (uint8_t)mcInputchar();
    if (ch != 0x1B) return ch;
    for (int w = 0; w < 20 && !mcCheckInput(); w++) mcBusywait(500);
    if (!mcCheckInput()) return 0x1B; /* Plain Esc */
    uint8_t b1 = (uint8_t)mcInputchar();
    if (b1 == '[') {
        for (int w = 0; w < 20 && !mcCheckInput(); w++) mcBusywait(500);
        if (mcCheckInput()) {
            uint8_t b2 = (uint8_t)mcInputchar();
            if (b2 == 'A') return 0x81; /* Up */
            if (b2 == 'B') return 0x82; /* Down */
            if (b2 == 'C') return 0x83; /* Right */
            if (b2 == 'D') return 0x84; /* Left */
            if (b2 == 'H') return 0x85; /* Home */
            if (b2 == 'F') return 0x86; /* End */
            if (b2 >= '1' && b2 <= '6') {
                for (int w = 0; w < 20 && !mcCheckInput(); w++) mcBusywait(500);
                if (mcCheckInput()) (void)mcInputchar(); /* Consume '~' */
                if (b2 == '1') return 0x85; /* Home */
                if (b2 == '3') return 0x87; /* Forward Delete */
                if (b2 == '4') return 0x86; /* End */
            }
        }
    }
    return 0;
}

void forth_screen_editor(uint16_t scr_num) {
    char grid[SCR_LINES][SCR_COLS];
    uint8_t raw[SCR_BLOCK_BYTES];

    forth_rw_block(raw, scr_num, 1);
    for (int r = 0; r < SCR_LINES; r++) {
        for (int c = 0; c < SCR_COLS; c++) {
            uint8_t ch = raw[r * SCR_COLS + c];
            grid[r][c] = (ch >= 32U && ch < 127U) ? (char)ch : ' ';
        }
    }

    int cur_r = 0, cur_c = 0;
    bool modified = false;
    bool ins_mode = true;

    mcPrint("\x1b[2J\x1b[H");

    while (true) {
        char buf[140];
        mcPrint("\x1b[?25l");

        /* Top cyan bar */
        snprintf(buf, sizeof(buf),
                 "\x1b[1;1H\x1b[0;30;46m fig-FORTH Screen Editor (%s)  Ctrl+S:Save  Ctrl+I:Ins/Ovr  Esc:Exit      \x1b[0m",
                 active_scr_file);
        mcPrint(buf);

        /* Top border */
        snprintf(buf, sizeof(buf),
                 "\x1b[3;4H\x1b[1;33;40m+--- SCR #%u (%s) ------------------------------------------------+\x1b[0m",
                 (unsigned)scr_num, modified ? "MODIFIED" : "Saved");
        mcPrint(buf);

        for (int r = 0; r < SCR_LINES; r++) {
            snprintf(buf, sizeof(buf), "\x1b[%d;2H\x1b[0;36;40m%2d\x1b[1;33;40m|\x1b[0;37;40m", r + 4, r);
            mcPrint(buf);
            for (int c = 0; c < SCR_COLS; c++) {
		    if (r == cur_r && c == cur_c) {
		        snprintf(buf, sizeof(buf), "\x1b[30;42m%c\x1b[37;40m", grid[r][c]);
		        mcPrint(buf);
		    } else {
		        mcPrintchar(grid[r][c]);
		    }
            }
            mcPrint("\x1b[1;33;40m|\x1b[0m");
        }

        mcPrint("\x1b[20;4H\x1b[1;33;40m+----------------------------------------------------------------+\x1b[0m");

        snprintf(buf, sizeof(buf),
                 "\x1b[22;1H\x1b[0;30;46m SCR:%u  Line:%02d  Col:%02d  Mode:%s  Arrows/Home/End/Enter/BS/Del             \x1b[0m",
                 (unsigned)scr_num, cur_r, cur_c, ins_mode ? "INS" : "OVR");
        mcPrint(buf);

        /* Park visible hardware cursor directly on active cell */
        snprintf(buf, sizeof(buf), "\x1b[%d;%dH\x1b[?25h", cur_r + 4, cur_c + 5);
        mcPrint(buf);

        uint8_t k = read_edit_key();
        if (k == 0x1B) { /* Esc */
            if (modified) {
                mcPrint("\x1b[24;4H\x1b[1;33;40mSave changes to SD card before exit? (Y/N): \x1b[0m");
                char ans = (char)mcInputchar();
                if (ans == 'y' || ans == 'Y') {
                    for (int r = 0; r < SCR_LINES; r++) memcpy(raw + r * SCR_COLS, grid[r], SCR_COLS);
                    forth_rw_block(raw, scr_num, 0);
                }
            }
            break;
        } else if (k == 0x13) { /* Ctrl+S */
            for (int r = 0; r < SCR_LINES; r++) memcpy(raw + r * SCR_COLS, grid[r], SCR_COLS);
            forth_rw_block(raw, scr_num, 0);
            modified = false;
        } else if (k == 0x09) { /* Ctrl+I / Tab toggles Insert/Overwrite */
            ins_mode = !ins_mode;
        } else if (k == 0x81) { /* Up */
            if (cur_r > 0) cur_r--;
        } else if (k == 0x82) { /* Down */
            if (cur_r < SCR_LINES - 1) cur_r++;
        } else if (k == 0x83) { /* Right */
            if (cur_c < SCR_COLS - 1) cur_c++;
            else if (cur_r < SCR_LINES - 1) { cur_r++; cur_c = 0; }
        } else if (k == 0x84) { /* Left */
            if (cur_c > 0) cur_c--;
            else if (cur_r > 0) { cur_r--; cur_c = SCR_COLS - 1; }
        } else if (k == 0x85) { /* Home */
            cur_c = 0;
        } else if (k == 0x86) { /* End */
            int last = SCR_COLS - 1;
            while (last > 0 && grid[cur_r][last] == ' ') last--;
            cur_c = (grid[cur_r][last] == ' ') ? 0 : (last < SCR_COLS - 1 ? last + 1 : last);
        } else if (k == '\r' || k == '\n') {
            if (cur_r < SCR_LINES - 1) { cur_r++; cur_c = 0; }
    } else if (k == 0x08 || k == 0x7F) { /* Backspace / Rubout (delete left) */
        if (cur_c > 0) {
            cur_c--;
            byte_memmove(&grid[cur_r][cur_c], &grid[cur_r][cur_c + 1], (size_t)(SCR_COLS - 1 - cur_c));
            grid[cur_r][SCR_COLS - 1] = ' ';
            modified = true;
        }
    } else if (k == 0x87) { /* Forward Delete (ESC [ 3 ~) */
        byte_memmove(&grid[cur_r][cur_c], &grid[cur_r][cur_c + 1], (size_t)(SCR_COLS - 1 - cur_c));
        grid[cur_r][SCR_COLS - 1] = ' ';
        modified = true;
        } else if (k >= 32 && k < 127) {
            if (ins_mode && cur_c < SCR_COLS - 1) {
                byte_memmove(&grid[cur_r][cur_c + 1], &grid[cur_r][cur_c], (size_t)(SCR_COLS - 1 - cur_c));
            }
            grid[cur_r][cur_c] = (char)k;
            modified = true;
            if (cur_c < SCR_COLS - 1) cur_c++;
            else if (cur_r < SCR_LINES - 1) { cur_r++; cur_c = 0; }
        }
    }

    mcPrint("\x1b[0m\x1b[?25h\x1b[2J\x1b[H");
}

/* Reserve 0x00002100..0x00007FFF inside .bss so C/libsdfat never overlaps fig-FORTH */
__attribute__((section(".forth_arena"), used))
static uint8_t forth_low_arena[0x5F00];

extern uint8_t forth_arena_pad[];
extern const uint8_t f68k_core_bin[];
extern const uint32_t f68k_core_bin_size;

int kmain(void) {
    *(volatile uint8_t *)forth_arena_pad = 0;
    forth_c_init();

    /* Copy assembled ORG $2100 fig-FORTH binary into 0x00002100..0x000046B0 */
    uint8_t *dst = (uint8_t *)0x00002100UL;
    memcpy(dst, f68k_core_bin, f68k_core_bin_size);

    /* Populate the 32-bit C function vector table at 0x00002104..0x00002117 */
    uint32_t *vecs = (uint32_t *)0x00002104UL;
    vecs[0] = (uint32_t)(uintptr_t)forth_rw_block;
    vecs[1] = (uint32_t)(uintptr_t)forth_screen_editor;
    vecs[2] = (uint32_t)(uintptr_t)forth_include_open;
    vecs[3] = (uint32_t)(uintptr_t)forth_include_getchar;
    vecs[4] = (uint32_t)(uintptr_t)forth_bye;

    /* Flush 68030 I-Cache & D-Cache before jumping to 0x00002100 */
    __asm__ volatile (
        "movec %%cacr, %%d0\n\t"
        "ori.l #0x0808, %%d0\n\t"
        "movec %%d0, %%cacr\n\t"
        : : : "d0", "memory"
    );

    void (*volatile entry)(void) = (void (*)(void))0x00002100UL;
    entry();
    return 0;
}
