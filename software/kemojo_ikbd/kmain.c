#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>
#include <fat_filelib.h>
#include "xosera_m68k_api.h"
#include "rosco_delay.h"
#include "boot_nvram.h"
#include "../common/mem_map.h"

extern uint8_t tsr_blob_start[];
extern uint8_t tsr_blob_end[];
extern uint8_t tsr_efp_checkinput[];
extern uint8_t tsr_efp_recvchar[];
extern uint8_t tsr_irq2_isr[];
extern uint8_t tsr_irq3_hook[];
extern uint8_t tsr_state_area[];

extern uint8_t tsr_efp_printchar[];
extern uint8_t tsr_efp_print[];
extern uint8_t tsr_efp_println[];
extern uint8_t tsr_trap15_hook[];

#define VDB_XOSERA_BASE_ADDR 0x0000117CUL
#define VEC_TRAP15_ADDR 0x000000BCUL

#define TSR_RESERVE_SZ 0x1000
#define STAGING_ADDR ((uint32_t)ROSCO_STAGE_ADDR)

#define ROM_EMUTOS_ADDR 0x00E10000UL
#define ROM_MEMMON_ADDR 0x00E50000UL
#define ROM_MEMMON_MAGIC 0x4D454D30UL /* "MEM0" at 0x00E50004 */

#define ROM_XTUI_ADDR 0x00E70000UL
#define ROM_XTUI_MAGIC 0x58545549UL /* "XTUI" at 0x00E70004 */

typedef void (*tsr_entry_fn)(void);

/* Forward declarations */
static void print_hex32(uint32_t v);
static uint32_t detect_ram_top(void);
static uint32_t get_vbr_safe(void);
static void flush_icache_safe(void);
static void init_duart_channel_a_115200(void);
static bool jump_to_rom_if_valid(char sel);
static void chain_load_binary(uint32_t tsr_base, const char *path);
static void apply_xosera_text_mode(char mode);
static void select_xosera_mode_at_boot(boot_nvram_cfg_t *cfg);
static char select_boot_program(boot_nvram_cfg_t *cfg);
static void apply_console_mode(uint32_t tsr_base, char con_mode);
static void select_console_at_boot(uint32_t tsr_base, boot_nvram_cfg_t *cfg);

static void print_hex32(uint32_t v) {
    const char hex[] = "0123456789ABCDEF";
    for (int i = 28; i >= 0; i -= 4) {
        mcPrintchar(hex[(v >> i) & 0x0F]);
    }
}

static uint32_t detect_ram_top(void) {
    uint32_t sp;
    __asm__ volatile("move.l %%sp, %0" : "=r"(sp));
    return (sp + 0xFFFFUL) & ~0xFFFFUL;
}

static uint32_t get_vbr_safe(void) {
    uint32_t vbr = 0;
    __asm__ volatile("move.l  0x00000010, %%a0\n\t"
                     "lea     1f(%%pc), %%a1\n\t"
                     "move.l  %%a1, 0x00000010\n\t"
                     "move.l  %%sp, %%a1\n\t"
                     ".word   0x4E7A, 0x0801\n\t" /* movec %vbr, %d0 (traps to 1f on 68000) */
                     "move.l  %%d0, %0\n\t"
                     "1:\n\t"
                     "move.l  %%a1, %%sp\n\t"
                     "move.l  %%a0, 0x00000010\n\t"
                     : "+r"(vbr)
                     :
                     : "d0", "a0", "a1", "cc", "memory");
    return vbr;
}

/* Safely flush instruction cache on 68020/68030; harmless no-op on 68000/68010 */
static void flush_icache_safe(void) {
    __asm__ volatile("move.l  0x00000010, %%a0\n\t" /* Save Illegal Instruction vector (#4) */
                     "lea     1f(%%pc), %%a1\n\t"
                     "move.l  %%a1, 0x00000010\n\t" /* Point vector #4 to fallback */
                     "move.l  %%sp, %%a1\n\t"       /* Save SP before potential exception frame */
                     ".word   0x4E7A, 0x0002\n\t"   /* movec %cacr, %d0 (traps to 1f on 68000) */
                     "ori.l   #0x0008, %%d0\n\t"    /* Set CI (Clear Instruction Cache) */
                     ".word   0x4E7B, 0x0002\n\t"   /* movec %d0, %cacr */
                     "1:\n\t"
                     "move.l  %%a1, %%sp\n\t"       /* Restore SP (discards 68000 exception frame) */
                     "move.l  %%a0, 0x00000010\n\t" /* Restore original vector #4 */
                     :
                     :
                     : "d0", "a0", "a1", "cc", "memory");
}

static void init_duart_channel_a_115200(void) {
    volatile uint8_t *const duart = (volatile uint8_t *)0x00F00000UL;
    duart[0x05] = 0x20; /* CRA: Reset receiver */
    duart[0x05] = 0x30; /* CRA: Reset transmitter */
    duart[0x05] = 0x10; /* CRA: Reset MR pointer to MR1A */
    duart[0x09] = 0x80; /* ACR: Baud rate set 2 (ACR[7]=1) */
    duart[0x01] = 0x13; /* MR1A: No parity, 8 bits/char */
    duart[0x01] = 0x07; /* MR2A: Normal mode, 1 stop bit */
    duart[0x03] = 0x88; /* CSRA: 115200 baud Tx/Rx */
    duart[0x05] = 0x05; /* CRA: Enable Tx and Rx */
}

static bool jump_to_rom_if_valid(char sel) {
    if (sel == 'R') {
        uint32_t magic = *(volatile uint32_t *)(ROM_MEMMON_ADDR + 4UL);
        if (magic != ROM_MEMMON_MAGIC) {
            mcPrintln("ERROR: Memmon not found at 0x00E50000 (missing MEM0 magic)!");
            return false;
        }
        mcPrintln("Jumping to ROM Memmon at 0x00E50000...\r\n");
        flush_icache_safe();
        ((void (*)(void))ROM_MEMMON_ADDR)();
        return true;
    }

    if (sel == 'X') {
        uint32_t magic = *(volatile uint32_t *)(ROM_XTUI_ADDR + 4UL);
        if (magic != ROM_XTUI_MAGIC) {
            mcPrintln("ERROR: xtui not found at 0x00E70000 (missing XTUI magic)!");
            return false;
        }
        mcPrintln("Jumping to ROM xtui at 0x00E70000...\r\n");
        flush_icache_safe();
        ((void (*)(void))ROM_XTUI_ADDR)();
        return true;
    }

    if (sel == 'E') {
        uint32_t first_long = *(volatile uint32_t *)ROM_EMUTOS_ADDR;
        if (first_long == 0xFFFFFFFFUL || first_long == 0x00000000UL) {
            mcPrintln("ERROR: No EmuTOS image found at 0x00E10000!");
            return false;
        }
        mcPrintln("Jumping to EmuTOS at 0x00E10000...\r\n");
        flush_icache_safe();
        ((void (*)(void))ROM_EMUTOS_ADDR)();
        return true;
    }

    return false;
}

/* Chain-load a binary (/SHELL.BIN or /MEMMON.BIN) from SD card into _LOAD_ADDRESS */
static void chain_load_binary(uint32_t tsr_base, const char *path) {
    mcPrint("Initializing SD card to chain-load ");
    mcPrint((char *)path);
    mcPrintln("...");

    if (!SD_FAT_initialize()) {
        mcPrintln("ERROR: SD card initialization failed!");
        return;
    }

    FL_FILE *f = fl_fopen(path, "r");
    if (!f) {
        mcPrint("ERROR: ");
        mcPrint((char *)path);
        mcPrintln(" not found on SD card!");
        return;
    }

    uint8_t *staging = (uint8_t *)STAGING_ADDR;
    uint32_t total = 0;
    int n;

    while ((n = fl_fread(staging + total, 1, 4096, f)) > 0) {
        total += (uint32_t)n;
    }
    fl_fclose(f);

    mcPrint("Loaded ");
    mcPrint((char *)path);
    mcPrint(" (0x");
    print_hex32(total);
    mcPrintln(" bytes). Launching...\r\n");

    /* Safe 68000–68030 copy-and-jump trampoline placed at tsr_base + 0x800 */
    static const uint16_t trampoline[] = {
        0x227C, 0x0000, 0x0000, /*  0: movea.l #_LOAD_ADDRESS, %a1 (patched) */
        0x207C, 0x0000, 0x0000, /*  3: movea.l #STAGING_ADDR, %a0  (patched) */
        0x203C, 0x0000, 0x0000, /*  6: move.l  #total_longs, %d0   (patched) */
        0x22D8,                 /*  9: .loop: move.l (%a0)+, (%a1)+ */
        0x5380,                 /* 10: subq.l  #1, %d0 */
        0x66FA,                 /* 11: bne.s   .loop */
        0x2078, 0x0010,         /* 12: movea.l 0x0010.w, %a0       (save vec #4) */
        0x43FA, 0x0012,         /* 14: lea     .done(%pc), %a1 */
        0x21C9, 0x0010,         /* 16: move.l  %a1, 0x0010.w */
        0x224F,                 /* 18: movea.l %sp, %a1 */
        0x4E7A, 0x0002,         /* 19: movec   %cacr, %d0 */
        0x0080, 0x0000, 0x0008, /* 21: ori.l   #0x0008, %d0 */
        0x4E7B, 0x0002,         /* 24: movec   %d0, %cacr */
        0x2E49,                 /* 26: .done: movea.l %a1, %sp */
        0x21C8, 0x0010,         /* 27: move.l  %a0, 0x0010.w       (restore vec #4) */
        0x4EF9, 0x0000, 0x0000  /* 29: jmp     _LOAD_ADDRESS        (patched) */
    };

    uint32_t load_addr = (uint32_t)(uintptr_t)_LOAD_ADDRESS;
    uint32_t total_longs = (total + 3) / 4;
    uint16_t *tramp_dst = (uint16_t *)(uintptr_t)(tsr_base + 0x800);

    memcpy(tramp_dst, trampoline, sizeof(trampoline));
    tramp_dst[1] = (uint16_t)(load_addr >> 16);
    tramp_dst[2] = (uint16_t)(load_addr & 0xFFFF);
    tramp_dst[4] = (uint16_t)(STAGING_ADDR >> 16);
    tramp_dst[5] = (uint16_t)(STAGING_ADDR & 0xFFFF);
    tramp_dst[7] = (uint16_t)(total_longs >> 16);
    tramp_dst[8] = (uint16_t)(total_longs & 0xFFFF);
    tramp_dst[30] = (uint16_t)(load_addr >> 16);
    tramp_dst[31] = (uint16_t)(load_addr & 0xFFFF);

    flush_icache_safe();

    /* Jump to high-RAM trampoline (never returns, avoids warm boot!) */
    ((void (*)(void))(uintptr_t)tramp_dst)();
}

static void apply_xosera_text_mode(char mode) {
    if (mode == '0') {
        mcPrintln("Skipping Xosera init (serial console mode).");
        return;
    }

    if (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR == 0) {
        mcPrintln("Xosera not detected; skipping VGA mode.");
        return;
    }

    xv_prep();

    bool wide = (mode == '2' || mode == '4');
    bool dense = (mode == '3' || mode == '4');

    uint8_t cfg = wide ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
    uint16_t width = wide ? 848 : 640;
    uint16_t cols = width / 8;

    bool ok = xosera_init(cfg);
    if (!ok || xosera_vid_width() != width) {
        xosera_init(XINIT_CONFIG_640x480);
        width = 640;
        cols = 80;
    }

    xreg_setw(PA_LINE_LEN, cols);
    xreg_setw(VID_RIGHT, width);
    mcPrint("\033c");

    if (dense) {
        mcPrint("\033)\033[2J\033[H"); /* Switch firmware to Font 1 (ST 8x8) -> 60 rows! */
    }
}

static void select_xosera_mode_at_boot(boot_nvram_cfg_t *cfg) {
    char def_mode = cfg->vid_mode;
    char def_str[2] = {def_mode, '\0'};

    mcPrintln("");
    mcPrint("Select Xosera Display Mode (auto-booting [");
    mcPrint(def_str);
    mcPrintln("] in 2s):");
    mcPrintln("  [0] Serial only (skip Xosera init)");
    mcPrintln("  [1] 80x30  (640x480 4:3, 8x16 font)");
    mcPrintln("  [2] 106x30 (848x480 Widescreen, 8x16 font)");
    mcPrintln("  [3] 80x60  (640x480 4:3, 8x8 compact font)");
    mcPrintln("  [4] 106x60 (848x480 Widescreen, 8x8 compact font)");
    mcPrint("Choice [0-4]: ");

    char choice = def_mode;
    bool changed = false;

    for (int i = 0; i < 200; i++) {
        if (mcCheckchar()) {
            char c = mcReadchar();
            if (c >= '0' && c <= '4') {
                choice = c;
                changed = (choice != def_mode);
                char echo[2] = {c, '\0'};
                mcPrintln(echo);
                break;
            } else if (c == '\r' || c == '\n') {
                mcPrintln(def_str);
                break;
            }
        }
        mcBusywait(10000);
    }

    if (changed && cfg->auto_save) {
        cfg->vid_mode = choice;
        (void)boot_nvram_save(cfg);
    }

    apply_xosera_text_mode(choice);
}

static char select_boot_program(boot_nvram_cfg_t *cfg) {
    char def_sel = cfg->boot_sel;
    char def_str[2] = {def_sel, '\0'};

    mcPrintln("");
    mcPrint("Select Boot Program (auto-booting [");
    mcPrint(def_str);
    mcPrintln("] in 2s):");
    mcPrintln("  [S] Shell      (/SHELL.BIN)");
    mcPrintln("  [M] Memmon SD  (/MEMMON.BIN)");
    mcPrintln("  [R] Memmon ROM (0x00E50000)");
    mcPrintln("  [X] XTUI ROM   (0x00E70000)");
    mcPrintln("  [E] EmuTOS ROM (0x00E10000)");
    mcPrint("  [C] Custom     (");
    mcPrint(cfg->custom_bin);
    mcPrintln(")");
    mcPrint("Choice [S/M/R/X/E/C]: ");

    char sel = def_sel;
    bool changed = false;

    for (int i = 0; i < 200; i++) {
        if (mcCheckchar()) {
            char c = mcReadchar();
            if (c == 'm' || c == 'M') {
                sel = 'M';
                changed = (sel != def_sel);
                mcPrintln("M");
                break;
            } else if (c == 'r' || c == 'R') {
                sel = 'R';
                changed = (sel != def_sel);
                mcPrintln("R");
                break;
            } else if (c == 'x' || c == 'X') {
                sel = 'X';
                changed = (sel != def_sel);
                mcPrintln("X");
                break;
            } else if (c == 'e' || c == 'E') {
                sel = 'E';
                changed = (sel != def_sel);
                mcPrintln("E");
                break;
            } else if (c == 'c' || c == 'C') {
                sel = 'C';
                changed = (sel != def_sel);
                mcPrintln("C");
                break;
            } else if (c == 's' || c == 'S') {
                sel = 'S';
                changed = (sel != def_sel);
                mcPrintln("S");
                break;
            } else if (c == '\r' || c == '\n') {
                mcPrintln(def_str);
                break;
            }
        }
        mcBusywait(10000);
    }

    if (changed && cfg->auto_save) {
        cfg->boot_sel = sel;
        (void)boot_nvram_save(cfg);
    }

    return sel;
}

static void apply_console_mode(uint32_t tsr_base, char con_mode) {
    bool has_xosera = (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR != 0);

    if (con_mode == 'V' && !has_xosera) {
        mcPrintln("Xosera not detected; staying on serial console.");
        return;
    }

    if (con_mode == 'S' || !has_xosera) {
        init_duart_channel_a_115200();

        uint32_t state_off = (uint32_t)(tsr_state_area - tsr_blob_start);
        uint8_t *st = (uint8_t *)(uintptr_t)(tsr_base + state_off);
        uint32_t vbr = get_vbr_safe();
        volatile uint32_t *vec_t15 = (volatile uint32_t *)(uintptr_t)(vbr + VEC_TRAP15_ADDR);

        *(uint32_t *)(st + 64) = (uint32_t)(uintptr_t)_EFP_PRINT;
        *(uint32_t *)(st + 68) = (uint32_t)(uintptr_t)_EFP_PRINTLN;
        *(uint32_t *)(st + 72) = (uint32_t)(uintptr_t)_EFP_PRINTCHAR;
        *(uint32_t *)(st + 76) = *vec_t15;

        _EFP_PRINT = (void (*)(void))(uintptr_t)(tsr_base + (uint32_t)(tsr_efp_print - tsr_blob_start));
        _EFP_PRINTLN = (void (*)(void))(uintptr_t)(tsr_base + (uint32_t)(tsr_efp_println - tsr_blob_start));
        _EFP_PRINTCHAR = (void (*)(void))(uintptr_t)(tsr_base + (uint32_t)(tsr_efp_printchar - tsr_blob_start));
        *vec_t15 = tsr_base + (uint32_t)(tsr_trap15_hook - tsr_blob_start);
        flush_icache_safe();

        mcPrintln("Console routed to DUART Channel A (Serial).");
    } else {
        mcPrintln("Console routed to Xosera VGA.");
    }
}

static void select_console_at_boot(uint32_t tsr_base, boot_nvram_cfg_t *cfg) {
    bool has_xosera = (*(volatile uint32_t *)VDB_XOSERA_BASE_ADDR != 0);
    if (!has_xosera) {
        apply_console_mode(tsr_base, 'S');
        return;
    }

    char def_con = cfg->con_mode;
    char def_str[2] = {def_con, '\0'};

    mcPrintln("");
    mcPrint("Select Console Output (auto-booting [");
    mcPrint(def_str);
    mcPrintln("] in 2s):");
    mcPrintln("  [A] Auto   (Xosera VGA if present, else Serial)");
    mcPrintln("  [V] VGA    (Force Xosera VGA)");
    mcPrintln("  [S] Serial (Force DUART Channel A Serial)");
    mcPrint("Choice [A/V/S]: ");

    char choice = def_con;
    bool changed = false;

    for (int i = 0; i < 200; i++) {
        if (mcCheckchar()) {
            char c = mcReadchar();
            if (c == 'a' || c == 'A') {
                choice = 'A';
                changed = (choice != def_con);
                mcPrintln("A");
                break;
            }
            if (c == 'v' || c == 'V') {
                choice = 'V';
                changed = (choice != def_con);
                mcPrintln("V");
                break;
            }
            if (c == 's' || c == 'S') {
                choice = 'S';
                changed = (choice != def_con);
                mcPrintln("S");
                break;
            }
            if (c == '\r' || c == '\n') {
                mcPrintln(def_str);
                break;
            }
        }
        mcBusywait(10000);
    }

    if (changed && cfg->auto_save) {
        cfg->con_mode = choice;
        (void)boot_nvram_save(cfg);
    }

    apply_console_mode(tsr_base, choice);
}

void kmain(void) {
    mcPrintln("==========================================");
    mcPrintln(" rosco_m68k Kemojo IKBD + RTC IRQ2 TSR    ");
    mcPrintln("==========================================");

    uint32_t cur_recv = (uint32_t)(uintptr_t)_EFP_INPUTCHAR;
    uint32_t blob_size = (uint32_t)(tsr_blob_end - tsr_blob_start);
    uint32_t state_off = (uint32_t)(tsr_state_area - tsr_blob_start);
    uint32_t ram_top = detect_ram_top();
    uint32_t guard_sz = (ram_top > 0x00100000UL) ? 0x10000UL : 0x4000UL;
    uint32_t tsr_base = ram_top - guard_sz - TSR_RESERVE_SZ;

    /* Quiesce hardware state that survives a warm reset (XR68C681 has no reset pin) */
    __asm__ volatile("move.w #0x2200, %sr");  /* Mask Level 1..2 IRQs during init */
    *(volatile uint8_t *)0x00F0000BUL = 0x00; /* DUART_IMR  = 0: disable all DUART IRQs */
    *(volatile uint8_t *)0x00F0001BUL = 0x00; /* DUART_OPCR = 0: OP0..OP7 GPIO outputs */
    *(volatile uint8_t *)0x00F0001FUL = 0x08; /* DUART_OPR_CLR: Red LED OFF */

    rdelay_calibrate();

    uint32_t check_base = cur_recv - (uint32_t)(tsr_efp_recvchar - tsr_blob_start);
    bool already_installed = false;

    if (check_base >= 0x00080000 && check_base < ram_top) {
        uint32_t magic = *(volatile uint32_t *)(uintptr_t)(check_base + state_off);
        if (magic == 0x494B4244) {
            already_installed = true;
            mcPrintln("Kemojo IKBD + RTC TSR already active.");
        }
    }

    if (!already_installed) {
        memcpy((void *)(uintptr_t)tsr_base, tsr_blob_start, blob_size);
        flush_icache_safe();

        uint32_t off_check = (uint32_t)(tsr_efp_checkinput - tsr_blob_start);
        uint32_t off_recv = (uint32_t)(tsr_efp_recvchar - tsr_blob_start);
        uint32_t off_irq2 = (uint32_t)(tsr_irq2_isr - tsr_blob_start);
        uint32_t off_irq3 = (uint32_t)(tsr_irq3_hook - tsr_blob_start);

        tsr_entry_fn relocated_init = (tsr_entry_fn)(uintptr_t)(tsr_base + 0);
        tsr_entry_fn relocated_check = (tsr_entry_fn)(uintptr_t)(tsr_base + off_check);
        tsr_entry_fn relocated_recv = (tsr_entry_fn)(uintptr_t)(tsr_base + off_recv);

        relocated_init();

        /* Patch both legacy and FW 2.42 console input vectors */
        _EFP_CHECKINPUT = relocated_check;
        _EFP_RECVCHAR = relocated_recv;
        _EFP_CHECKCHAR = relocated_check;
        _EFP_INPUTCHAR = relocated_recv;

        /* Hook Level 2 (RTC IRQ2) and chain the active 100Hz DUART timer vector */
        uint32_t vbr = get_vbr_safe();
        uint8_t duart_vec = *(volatile uint8_t *)0x00F00019UL;
        if (duart_vec == 0x0F || duart_vec == 0x00) {
            duart_vec = 27; /* Autovector fallback if IVR uninitialized */
        }

        volatile uint32_t *vec24 = (volatile uint32_t *)(uintptr_t)(vbr + 24UL * 4UL);
        volatile uint32_t *vec26 = (volatile uint32_t *)(uintptr_t)(vbr + 26UL * 4UL);
        volatile uint32_t *vec_tick = (volatile uint32_t *)(uintptr_t)(vbr + (uint32_t)duart_vec * 4UL);

        uint8_t *st = (uint8_t *)(uintptr_t)(tsr_base + state_off);
        *(uint32_t *)(st + 16) = *vec_tick; /* Save original ROM 100Hz handler */

        *vec24 = tsr_base + off_irq2;
        *vec26 = tsr_base + off_irq2;
        *vec_tick = tsr_base + off_irq3;
        *(volatile uint8_t *)0x00F0000BUL = 0x08; /* DUART_IMR: Re-enable 100Hz Counter/Timer IRQ3! */
        flush_icache_safe();

        /* Set CPU SR IPL mask to 1 so IRQ2 (RTC) and IRQ3 (100Hz) are active */
        uint16_t sr = 0;
        __asm__ volatile("move.w %%sr, %0" : "=d"(sr));
        sr = (uint16_t)((sr & 0xF8FFU) | 0x0100U);
        __asm__ volatile("move.w %0, %%sr" : : "d"(sr) : "cc");

        mcPrint("Installed TSR at: 0x");
        print_hex32(tsr_base);
        mcPrintln("");
    }

    boot_nvram_cfg_t boot_cfg;
    if (boot_nvram_load(&boot_cfg)) {
        mcPrintln("Loaded boot defaults from DS1307 NVRAM.");
    }

    select_xosera_mode_at_boot(&boot_cfg);
    select_console_at_boot(tsr_base, &boot_cfg);

    char boot_sel = select_boot_program(&boot_cfg);
    if (boot_sel == 'R' || boot_sel == 'X' || boot_sel == 'E') {
        if (!jump_to_rom_if_valid(boot_sel)) {
            chain_load_binary(tsr_base, "/SHELL.BIN");
        }
        return;
    }

    const char *boot_path = "/SHELL.BIN";
    if (boot_sel == 'M')
        boot_path = "/MEMMON.BIN";
    else if (boot_sel == 'C' && boot_cfg.custom_bin[0] != '\0')
        boot_path = boot_cfg.custom_bin;

    chain_load_binary(tsr_base, boot_path);
}
