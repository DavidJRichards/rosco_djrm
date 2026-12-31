#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"
#include "forth_scr_edit.h"
#include "xtui_rom_api.h"

#define SCR_FILE_PATH "/FORTH.SCR"
#define SCR_LINES 16
#define SCR_COLS 64
#define SCR_BLOCK_BYTES 1024U
#define SCR_FILE_STRIDE 1040U /* 16 lines * (64 ASCII chars + '\n') */

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL

static bool sd_ready = false;
static char active_scr_file[64] = SCR_FILE_PATH;

/* Plain .FTH text file stream state for INCLUDE */
static FILE *inc_file = NULL;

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

void forth_rw_block(uint8_t *addr, uint16_t blk, uint16_t is_read) {
    const xtui_rom_api_t *rom = xtui_rom_get_api();
    if (rom) {
        rom->rw_forth_block(active_scr_file, addr, blk, is_read);
        return;
    }
    forth_rw_block_file(active_scr_file, addr, blk, is_read);
}

void forth_screen_editor(uint16_t scr_num) {
    const xtui_rom_api_t *rom = xtui_rom_get_api();
    if (rom) {
        rom->edit_forth_screen(active_scr_file, scr_num);
        return;
    }
    forth_screen_editor_file(active_scr_file, scr_num);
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
            }
        }
    }
    return 0;
}

/* Reserve 0x00002100..0x00007FFF inside .bss so C/libsdfat never overlaps fig-FORTH */
__attribute__((section(".forth_arena"), used)) static uint8_t forth_low_arena[0x5F00];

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
    __asm__ volatile("movec %%cacr, %%d0\n\t"
                     "ori.l #0x0808, %%d0\n\t"
                     "movec %%d0, %%cacr\n\t"
                     :
                     :
                     : "d0", "memory");

    void (*volatile entry)(void) = (void (*)(void))0x00002100UL;
    entry();
    return 0;
}
