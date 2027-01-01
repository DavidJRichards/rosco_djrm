#include "mon_cmd.h"
#include <ctype.h>
#include <string.h>
#include <machine.h>
#include <stdio.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "debug.h"
#include "../mem_map.h"
#include "../sd_part.h"
#include "../rosco_args.h"

extern void cmd_regs(char *args);
extern void cmd_bp(char *args);
extern void cmd_bpclear(char *args);
extern void cmd_syms(char *args);

#include "asm.h"
#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "rosco_io_irq.h"
#include "rosco_parallel.h"
#include "i2c.h"
#include "irq.h"
#include "sdload.h"
#include "disasm.h"
#include "partest.h"
#include "logger.h"
#include "kermit_rx.h"
#include "vidmode.h"
#include "boot_nvram.h"
#include "serial_con.h"

uint32_t last_load_addr = 0x00028000UL;
uint32_t last_load_len = 0;

static void cmd_peek(char width, char *args) {
    uint32_t addr;
    if (!parse_hex(&args, &addr)) {
        e68Println("Usage: rb/rw/rl <addr>");
        return;
    }
    e68Print("0x");
    print_hex32(addr);
    e68Print(" -> ");
    if (width == 'b') {
        uint8_t v = 0;
        if (safe_read8(addr, &v)) {
            e68Print("0x");
            print_hex8(v);
        } else
            e68Print("[BUS ERROR]");
    } else if (width == 'w') {
        uint16_t v = 0;
        if (safe_read16(addr, &v)) {
            e68Print("0x");
            print_hex16(v);
        } else
            e68Print("[BUS ERROR]");
    } else {
        uint32_t v = 0;
        if (safe_read32(addr, &v)) {
            e68Print("0x");
            print_hex32(v);
        } else
            e68Print("[BUS ERROR]");
    }
    e68Println("");
}

static void cmd_poke(char width, char *args) {
    uint32_t addr, val;
    if (!parse_hex(&args, &addr) || !parse_hex(&args, &val)) {
        e68Println("Usage: wb/ww/wl <addr> <val>");
        return;
    }
    bool ok = (width == 'b')   ? safe_write8(addr, (uint8_t)val)
              : (width == 'w') ? safe_write16(addr, (uint16_t)val)
                               : safe_write32(addr, val);
    if (!ok) {
        e68Print("[BUS ERROR] writing to 0x");
        print_hex32(addr);
        e68Println("");
        return;
    }
    e68Print("Wrote 0x");
    if (width == 'b')
        print_hex8((uint8_t)val);
    else if (width == 'w')
        print_hex16((uint16_t)val);
    else
        print_hex32(val);
    e68Print(" to 0x");
    print_hex32(addr);
    e68Println("");
}

static void cmd_dump(char width, char *args, uint32_t *last_addr) {
    uint32_t addr = *last_addr, len = 0x80;
    if (parse_hex(&args, &addr)) parse_hex(&args, &len);
    if (len == 0) len = 0x10;

    uint32_t end_addr = addr + len;
    while (addr < end_addr) {
        e68Print("0x");
        print_hex32(addr);
        e68Print(": ");
        if (width == 'b') {
            for (uint32_t i = 0; i < 16; i++) {
                uint8_t v = 0;
                if (addr + i >= end_addr)
                    e68Print("   ");
                else {
                    if (safe_read8(addr + i, &v))
                        print_hex8(v);
                    else
                        e68Print("XX");
                    print_char(' ');
                }
                if (i == 7) print_char(' ');
            }
        } else if (width == 'w') {
            for (uint32_t i = 0; i < 16; i += 2) {
                uint16_t v = 0;
                if (addr + i >= end_addr)
                    e68Print("     ");
                else {
                    if (safe_read16(addr + i, &v))
                        print_hex16(v);
                    else
                        e68Print("XXXX");
                    print_char(' ');
                }
            }
        } else {
            for (uint32_t i = 0; i < 16; i += 4) {
                uint32_t v = 0;
                if (addr + i >= end_addr)
                    e68Print("         ");
                else {
                    if (safe_read32(addr + i, &v))
                        print_hex32(v);
                    else
                        e68Print("XXXXXXXX");
                    print_char(' ');
                }
            }
        }
        e68Print(" |");
        for (uint32_t i = 0; i < 16 && (addr + i < end_addr); i++) {
            uint8_t c = 0;
            if (safe_read8(addr + i, &c))
                print_char((c >= 32 && c <= 126) ? (char)c : '.');
            else
                print_char('!');
        }
        e68Println("|");
        addr += 16;
    }
    *last_addr = addr;
}

static void cmd_scope(bool is_write, char width, char *args) {
    uint32_t addr, val = 0;
    if (!parse_hex(&args, &addr) || (is_write && !parse_hex(&args, &val))) {
        e68Println(is_write ? "Usage: sb/sw/sl <addr> <val>" : "Usage: lb/lw/ll <addr>");
        return;
    }
    e68Print("Looping at 0x");
    print_hex32(addr);
    e68Println(" (press any key to stop)...");
    while (!mcCheckchar()) {
        bool ok;
        if (is_write) {
            ok = (width == 'b')   ? safe_write8(addr, (uint8_t)val)
                 : (width == 'w') ? safe_write16(addr, (uint16_t)val)
                                  : safe_write32(addr, val);
        } else {
            uint8_t b;
            uint16_t w;
            uint32_t l;
            ok = (width == 'b') ? safe_read8(addr, &b) : (width == 'w') ? safe_read16(addr, &w) : safe_read32(addr, &l);
        }
        if (!ok) {
            e68Println("[BUS ERROR] Stopped.");
            return;
        }
    }
    (void)mcReadchar();
    e68Println("Loop stopped.");
}

static void cmd_blink(char *args) {
    uint32_t addr, ms = 250;
    if (!parse_hex(&args, &addr)) {
        e68Println("Usage: blink <addr> [hex_ms]");
        return;
    }
    parse_hex(&args, &ms);
    if (ms == 0) ms = 1;

    e68Print("Blinking at 0x");
    print_hex32(addr);
    e68Println(" (press any key to stop)...");

    uint8_t pattern = 0x55;
    while (!mcCheckchar()) {
        if (!safe_write8(addr, pattern)) {
            e68Println("\r\n[BUS ERROR] Stopped.");
            return;
        }
        print_char(pattern == 0x55 ? '1' : '0');
        pattern = (uint8_t)~pattern;
        rdelay_ms(ms);
    }
    (void)mcReadchar();
    e68Println("\r\nBlink stopped.");
}

static void cmd_watch(char *args) {
    uint32_t addr, mask = 0xFF;
    if (!parse_hex(&args, &addr)) {
        e68Println("Usage: watch <addr> [mask]");
        return;
    }
    parse_hex(&args, &mask);

    uint8_t raw = 0;
    if (!safe_read8(addr, &raw)) {
        e68Println("[BUS ERROR] Cannot read initial state.");
        return;
    }
    uint8_t last_val = (uint8_t)(raw & mask);

    e68Print("Watching 0x");
    print_hex32(addr);
    e68Print(" mask 0x");
    print_hex8((uint8_t)mask);
    e68Print(" (initial: 0x");
    print_hex8(last_val);
    e68Println(") - press any key to stop...");

    while (!mcCheckchar()) {
        if (!safe_read8(addr, &raw)) {
            e68Println("[BUS ERROR] Stopped.");
            return;
        }
        uint8_t val = (uint8_t)(raw & mask);
        if (val != last_val) {
            e68Print("  0x");
            print_hex8(last_val);
            e68Print(" -> 0x");
            print_hex8(val);
            e68Print("  [");
            for (int b = 7; b >= 0; b--)
                print_char((val & (1 << b)) ? '1' : '0');
            e68Println("]");
            last_val = val;
        }
    }
    (void)mcReadchar();
    e68Println("Watch stopped.");
}

static void cmd_scan(char *args) {
    uint32_t start, end, step = 0x10000;
    if (!parse_hex(&args, &start) || !parse_hex(&args, &end) || start > end) {
        e68Println("Usage: scan <start_addr> <end_addr> [step]");
        return;
    }
    parse_hex(&args, &step);
    if (step == 0) step = 0x10000;

    e68Print("Scanning 0x");
    print_hex32(start);
    e68Print(" to 0x");
    print_hex32(end);
    e68Println(" (press any key to abort)...");

    uint32_t addr = start;
    uint32_t found = 0;
    while (addr <= end) {
        if (mcCheckchar()) {
            (void)mcReadchar();
            e68Println("Scan aborted.");
            return;
        }
        uint8_t val = 0;
        if (safe_read8(addr, &val)) {
            e68Print("  ACTIVE: 0x");
            print_hex32(addr);
            e68Print(" (read 0x");
            print_hex8(val);
            e68Println(")");
            found++;
        }
        if (addr > 0xFFFFFFFFUL - step) break;
        addr += step;
    }
    e68Println(found == 0 ? "No active addresses found (all returned BERR)." : "Scan complete.");
}

extern void mon_exec_with_return(uint32_t addr);

__asm__(".text\n\t"
        ".align 2\n\t"
        "mon_exec_with_return:\n\t"
        "   move.l  4(%sp), %a0\n\t"
        "   movem.l %d2-%d7/%a2-%a6, -(%sp)\n\t"
        "   move.l  %sp, mon_saved_sp\n\t"
        "   move.l  %sp, %a1\n\t"
        "   lea.l   mon_saved_stk, %a2\n\t"
        "   moveq   #63, %d0\n\t"
        "1: move.l  (%a1)+, (%a2)+\n\t"
        "   dbra    %d0, 1b\n\t"
        "   move.l  0x00000490, %d0\n\t"
        "   move.l  %d0, mon_saved_efp_exit\n\t"
        "   lea.l   .mon_prog_exit(%pc), %a1\n\t"
        "   move.l  %a1, 0x00000490\n\t"
        "   jmp     (%a0)\n\t"
        ".mon_prog_exit:\n\t"
        "   move.l  mon_saved_efp_exit, %d0\n\t"
        "   move.l  %d0, 0x00000490\n\t"
        "   move.l  mon_saved_sp, %sp\n\t"
        "   move.l  %sp, %a1\n\t"
        "   lea.l   mon_saved_stk, %a2\n\t"
        "   moveq   #63, %d0\n\t"
        "2: move.l  (%a2)+, (%a1)+\n\t"
        "   dbra    %d0, 2b\n\t"
        "   movem.l (%sp)+, %d2-%d7/%a2-%a6\n\t"
        "   rts\n\t"
        ".bss\n\t"
        ".align 2\n\t"
        "mon_saved_sp:\n\t"
        "   .long 0\n\t"
        "mon_saved_efp_exit:\n\t"
        "   .long 0\n\t"
        "mon_saved_stk:\n\t"
        "   .space 256\n\t"
        ".text\n\t");

static void cmd_go(uint32_t default_addr, char *args) {
    uint32_t addr = default_addr;
    char *trimmed = skip_spaces(args);

    if (*trimmed != '\0') {
        if (!parse_hex(&trimmed, &addr)) {
            e68Print("Usage: go [hex_addr]  (default 0x");
            print_hex32(default_addr);
            e68Println(")");
            return;
        }
    }
    if ((addr & 1UL) != 0) {
        e68Println("Error: Execution address must be even.");
        return;
    }
    uint16_t first_word = 0;
    if (!safe_read16(addr, &first_word)) {
        e68Print("[BUS ERROR] No memory/ROM mapped at 0x");
        print_hex32(addr);
        e68Println("");
        return;
    }
    e68Print("Executing at 0x");
    print_hex32(addr);
    e68Println("...");
    flush_caches();
    mon_exec_with_return(addr);
    e68Println("Returned to monitor.");
}

void cmd_disasm(char *args, uint32_t *last_addr) {
    uint32_t addr = *last_addr;
    uint32_t count = 16;
    if (parse_hex(&args, &addr)) parse_hex(&args, &count);
    if (count == 0) count = 16;
    if ((addr & 1UL) != 0) {
        e68Println("Error: Disassembly address must be even.");
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint16_t first_word = 0;
        if (!safe_read16(addr, &first_word)) {
            e68Print("0x");
            print_hex32(addr);
            e68Println(": [BUS ERROR]");
            break;
        }
        addr = disasm_one_instruction(addr);
    }
    *last_addr = addr;
}

static void cmd_bootcfg(char *args) {
    boot_nvram_cfg_t cfg;
    bool valid = boot_nvram_load(&cfg);
    char *p = skip_spaces(args);

    if (*p == '\0') {
        e68Print("DS1307 Boot NVRAM : ");
        e68Println(valid ? "VALID (0x08..0x1F)" : "UNINITIALIZED (using defaults)");
        e68Print("  Video Mode      : [");
        print_char(cfg.vid_mode);
        e68Println("]  (0=Skip, 1=80x30, 2=106x30, 3=80x60, 4=106x60)");
        e68Print("  Console Output  : [");
        print_char(cfg.con_mode);
        e68Println("]  (A=Auto, V=VGA, S=Serial)");
        e68Print("  Boot Target     : [");
        print_char(cfg.boot_sel);
        e68Println("]  (S=Shell, M=Memmon SD, R=Memmon ROM, E=EmuTOS, C=Custom)");
        e68Print("  Custom Binary   : ");
        e68Println(cfg.custom_bin);
        e68Print("  Remember Choice : ");
        e68Println(cfg.auto_save ? "ON (auto-saves last pick)" : "OFF (locked default)");
        e68Println(
            "Usage: bootcfg mode <0-4> | con <A|V|S> | boot <S|M|R|X|E|C> | file </NAME.BIN> | auto <0|1> | reset");
        return;
    }

    if (strncmp(p, "mode", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        if (*v >= '0' && *v <= '4')
            cfg.vid_mode = *v;
        else {
            e68Println("Error: mode must be 0..4");
            return;
        }
    } else if (strncmp(p, "con", 3) == 0 && (p[3] == ' ' || p[3] == '\t')) {
        char *v = skip_spaces(p + 3);
        char c = (char)((*v >= 'a' && *v <= 'z') ? (*v - 32) : *v);
        if (c == 'A' || c == 'V' || c == 'S')
            cfg.con_mode = c;
        else {
            e68Println("Error: con must be A (Auto), V (VGA), or S (Serial)");
            return;
        }
    } else if (strncmp(p, "boot", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        char c = (char)((*v >= 'a' && *v <= 'z') ? (*v - 32) : *v);
        if (c == 'S' || c == 'M' || c == 'R' || c == 'X' || c == 'E' || c == 'C')
            cfg.boot_sel = c;
        else {
            e68Println("Error: boot target must be S, M, R, X, E, or C");
            return;
        }
    } else if (strncmp(p, "file", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        if (*v == '\0') {
            e68Println("Error: specify filename");
            return;
        }
        int j = 0;
        if (*v != '/') cfg.custom_bin[j++] = '/';
        while (*v != '\0' && *v != ' ' && *v != '\t' && j < (int)BOOT_NV_CUSTOM_LEN - 1) {
            char c = *v++;
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            cfg.custom_bin[j++] = c;
        }
        cfg.custom_bin[j] = '\0';
        cfg.boot_sel = 'C';
    } else if (strncmp(p, "auto", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        if (*v == '0' || *v == '1')
            cfg.auto_save = (uint8_t)(*v - '0');
        else {
            e68Println("Error: auto must be 0 or 1");
            return;
        }
    } else if (strncmp(p, "reset", 5) == 0) {
        boot_nvram_defaults(&cfg);
    } else {
        e68Println(
            "Usage: bootcfg mode <0-4> | con <A|V|S> | boot <S|M|R|E|C> | file </NAME.BIN> | auto <0|1> | reset");
        return;
    }

    if (boot_nvram_save(&cfg))
        e68Println("Saved boot settings to DS1307 NVRAM.");
    else
        e68Println("[ERR] DS1307 RTC not detected on I2C bus.");
}

static void cmd_bits(char *args) {
    uint32_t addr, init_val = 0;
    if (!parse_hex(&args, &addr)) {
        e68Println("Usage: bits <addr> [init_hex]");
        return;
    }
    parse_hex(&args, &init_val);
    uint8_t val = (uint8_t)init_val;

    e68Print("Interactive Bit Control at 0x");
    print_hex32(addr);
    e68Println(" (keys 0-7 toggle bit, c=clear, s=set all, q/ESC=exit)");

    while (1) {
        if (!safe_write8(addr, val)) {
            e68Println("\r\n[BUS ERROR] Stopped.");
            return;
        }
        e68Print("\r  Val: 0x");
        print_hex8(val);
        e68Print("  [7..0]: ");
        for (int b = 7; b >= 0; b--) {
            print_char((val & (1 << b)) ? '1' : '0');
            if (b == 4) print_char(' ');
        }
        e68Print("   ");

        char ch = mcReadchar();
        if (ch >= '0' && ch <= '7')
            val ^= (uint8_t)(1U << (ch - '0'));
        else if (ch == 'c' || ch == 'C')
            val = 0x00;
        else if (ch == 's' || ch == 'S')
            val = 0xFF;
        else if (ch == 'q' || ch == 'Q' || ch == 27 || ch == '\r' || ch == '\n')
            break;
    }
    e68Println("\r\nBit control exited.");
}

static void cmd_part(char *args) {
    if (!sd_part_init()) {
        e68Println("[ERR] SD card not detected.");
        return;
    }
    char *p = skip_spaces(args);
    if (*p == '\0') {
        int cur = sd_part_current();
        e68Println("MBR FAT Partitions:");
        for (int i = 0; i < SD_MAX_PARTITIONS; i++) {
            const sd_part_info_t *pi = sd_part_get_info(i);
            if (!pi || !pi->valid) continue;
            char line[80];
            uint32_t mb = pi->sector_count / 2048UL;
            snprintf(line, sizeof(line), "  [%d] Type 0x%02X | LBA 0x%08lX | %lu MB%s", i, pi->type,
                     (unsigned long)pi->lba_start, (unsigned long)mb, (i == cur) ? "  <-- ACTIVE" : "");
            e68Println(line);
        }
        e68Println("Usage: part <0-3>");
        return;
    }
    int idx = *p - '0';
    if (idx < 0 || idx >= SD_MAX_PARTITIONS || p[1] != '\0') {
        e68Println("Usage: part <0-3>");
        return;
    }
    if (sd_part_mount(idx)) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Mounted SD partition %d.", idx);
        e68Println(msg);
    } else {
        e68Println("[ERR] Partition invalid or mount failed.");
    }
}

void mon_print_help(void) {
    e68Println("\r\n--- rosco_m68k Pro (68030) Monitor ---");
    e68Println("  dis [addr] [lines]     - Disassemble 68000/68030 code");
    e68Println("  asm [addr]             - Interactive 68000/68030 single-line assembler");
    e68Println("  rb/rw/rl <addr>        - Safe Read");
    e68Println("  wb/ww/wl <addr> <val>  - Safe Write");
    e68Println("  db/dw/dl [addr] [len]  - Dump (XX = BERR)");
    e68Println("  lb/lw/ll <addr>        - Scope Read Loop");
    e68Println("  sb/sw/sl <addr> <val>  - Scope Write Loop");
    e68Println("  blink <addr> [speed]   - Blink LEDs (0x55/0xAA toggle)");
    e68Println("  watch <addr> [mask]    - Watch byte changes (binary + hex)");
    e68Println("  scan <start> <end> [s] - Scan bus for active addresses");
    e68Println("  pldtest / partest [ms] - Test ATF22V10C / 74HCT574-541 ports");
    e68Println("  bits <addr> [val]      - Interactive 0-7 bit toggler");
    e68Println("  i2cscan / i2cr / i2cw  - I2C Scan / Read / Write");
    e68Println("  rtc [YY MM DD HH MM SS]- Read/Set DS1307 RTC (0x68)");
    e68Println("  ee24 <addr16> [val]    - Read/Write 24C32 EEPROM (0x50)");
    e68Println("  temp / owid            - Read DS18B20 temp / 64-bit ROM ID");
    e68Println("  irqtest [2|3|5|6]      - Test JP3 IRQ with DS1307 1Hz SQW");
    e68Println("  btnirq / logger        - Debounced button IRQ / data logger");
    e68Println("  part [0-3]             - List/select SD card FAT partition");
    e68Println("  load <file> [addr] | save <file> <start> <end|+len>");
    e68Println("  run <file> [args...] | rx | rxs | rxg | go [addr]");
    e68Println("  reg / bp / bc / sym    - Registers, breakpoints, symbols");
    e68Println("  mode [1-4] | bootcfg | con [serial|vga]");
    e68Println("  c / f / cls / q / ?    - Cache/Flush/Cls/Quit/Help\r\n");
}

void mon_init(mon_state_t *st) {
    st->current_addr = 0x00F00000UL;
    st->last_load_addr = last_load_addr;
    st->last_load_len = last_load_len;
    st->quit_requested = false;
}

bool mon_exec_line(mon_state_t *st, char *line) {
    char *p = skip_spaces(line);
    if (*p == '\0') return true;

    if (strncmp(p, "cls", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        e68ClearScr();
        return true;
    }
    if (strncmp(p, "blink", 5) == 0 && (p[5] == '\0' || p[5] == ' ')) {
        cmd_blink(p + 5);
        return true;
    }
    if (strncmp(p, "bits", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        cmd_bits(p + 4);
        return true;
    }
    if (strncmp(p, "watch", 5) == 0 && (p[5] == '\0' || p[5] == ' ')) {
        cmd_watch(p + 5);
        return true;
    }
    if (strncmp(p, "scan", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        cmd_scan(p + 4);
        return true;
    }
    if (strncmp(p, "go", 2) == 0 && (p[2] == '\0' || p[2] == ' ')) {
        cmd_go(last_load_addr, p + 2);
        return true;
    }
    if (strncmp(p, "load", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        cmd_load(p + 4);
        return true;
    }
    if (strncmp(p, "save", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        cmd_save(p + 4);
        return true;
    }
    if (strncmp(p, "part", 4) == 0 && (p[4] == '\0' || p[4] == ' ' || p[4] == '\t')) {
        cmd_part(p + 4);
        return true;
    }
    if (strncmp(p, "run", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
        char *rest = skip_spaces(p + 3);
        if (*rest == '\0') {
            e68Println("Usage: run <filename> [arg1 arg2 ...]");
        } else {
            char fname[64];
            int fn_len = 0;
            while (*rest && *rest != ' ' && *rest != '\t' && fn_len < (int)sizeof(fname) - 1) {
                fname[fn_len++] = *rest++;
            }
            fname[fn_len] = '\0';
            char *run_args = skip_spaces(rest);
            if (load_sd_binary(fname, (uint32_t)ROSCO_STAGE_ADDR)) {
                char empty_arg[1] = "";
                rosco_set_args_from_cmdline(fname, run_args);
                cmd_go((uint32_t)ROSCO_STAGE_ADDR, empty_arg);
            }
        }
        return true;
    }
    if (strncmp(p, "rxs", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
        cmd_rx(p + 3, true);
        return true;
    }
    if (strncmp(p, "rxg", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
        cmd_rx(p + 3, true);
        char empty_arg[1] = "";
        cmd_go((uint32_t)ROSCO_STAGE_ADDR, empty_arg);
        return true;
    }
    if (strncmp(p, "rx", 2) == 0 && (p[2] == '\0' || p[2] == ' ' || p[2] == '\t')) {
        cmd_rx(p + 2, false);
        return true;
    }
    if (strncmp(p, "dis", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        cmd_disasm(p + 3, &st->current_addr);
        return true;
    }
    if (strncmp(p, "asm", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        cmd_asm(p + 3, &st->current_addr);
        return true;
    }
    if (strncmp(p, "partest", 7) == 0 && (p[7] == '\0' || p[7] == ' ')) {
        cmd_partest(p + 7);
        return true;
    }
    if (strcmp(p, "logger") == 0) {
        cmd_logger();
        return true;
    }
    if (strncmp(p, "mode", 4) == 0 && (p[4] == '\0' || p[4] == ' ' || p[4] == '\t')) {
        cmd_mode(p + 4);
        return true;
    }
    if (strncmp(p, "bootcfg", 7) == 0 && (p[7] == '\0' || p[7] == ' ' || p[7] == '\t')) {
        cmd_bootcfg(p + 7);
        return true;
    }
    if (strncmp(p, "con", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
        const char *arg = skip_spaces(p + 3);
        if (strcmp(arg, "serial") == 0 || strcmp(arg, "s") == 0) {
            serial_con_enable();
            e68Println("Console routed to DUART Channel A (serial).");
        } else if (strcmp(arg, "vga") == 0 || strcmp(arg, "v") == 0) {
            if (serial_con_restore())
                e68Println("Console restored to Xosera VGA.");
            else
                e68Println("Xosera not detected; staying on serial console.");
        }
        return true;
    }
    if (strncmp(p, "pldtest", 7) == 0 && (p[7] == '\0' || p[7] == ' ')) {
        if (check_exp_board()) cmd_pldtest();
        return true;
    }
    if (strncmp(p, "i2cscan", 7) == 0 && (p[7] == '\0' || p[7] == ' ')) {
        if (check_exp_board()) cmd_i2cscan();
        return true;
    }
    if (strncmp(p, "i2cr", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        if (check_exp_board()) cmd_i2cr(p + 4);
        return true;
    }
    if (strncmp(p, "i2cw", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        if (check_exp_board()) cmd_i2cw(p + 4);
        return true;
    }
    if (strncmp(p, "rtc", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        if (check_exp_board()) cmd_rtc(p + 3);
        return true;
    }
    if (strncmp(p, "ee24", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        if (check_exp_board()) cmd_ee24(p + 4);
        return true;
    }
    if (strncmp(p, "temp", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        if (check_exp_board()) cmd_temp();
        return true;
    }
    if (strncmp(p, "owid", 4) == 0 && (p[4] == '\0' || p[4] == ' ')) {
        if (check_exp_board()) cmd_owid();
        return true;
    }
    if (strncmp(p, "irqtest", 7) == 0 && (p[7] == '\0' || p[7] == ' ')) {
        if (check_exp_board()) cmd_irqtest(p + 7);
        return true;
    }
    if (strncmp(p, "btnirq", 6) == 0 && (p[6] == '\0' || p[6] == ' ')) {
        if (check_exp_board()) cmd_btnirq();
        return true;
    }
    if (strncmp(p, "reg", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        cmd_regs(p + 3);
        return true;
    }
    if (strncmp(p, "bp", 2) == 0 && (p[2] == '\0' || p[2] == ' ')) {
        cmd_bp(p + 2);
        return true;
    }
    if (strncmp(p, "bc", 2) == 0 && (p[2] == '\0' || p[2] == ' ')) {
        cmd_bpclear(p + 2);
        return true;
    }
    if (strncmp(p, "sym", 3) == 0 && (p[3] == '\0' || p[3] == ' ')) {
        cmd_syms(p + 3);
        return true;
    }

    char cmd = (char)tolower((unsigned char)*p++);
    char w = (char)tolower((unsigned char)*p);

    if (cmd == 'r' && (w == 'b' || w == 'w' || w == 'l'))
        cmd_peek(w, p + 1);
    else if (cmd == 'w' && (w == 'b' || w == 'w' || w == 'l'))
        cmd_poke(w, p + 1);
    else if (cmd == 'd' && (w == 'b' || w == 'w' || w == 'l'))
        cmd_dump(w, p + 1, &st->current_addr);
    else if (cmd == 'd' && (*p == '\0' || *p == ' '))
        cmd_dump('b', p, &st->current_addr);
    else if (cmd == 'l' && (w == 'b' || w == 'w' || w == 'l'))
        cmd_scope(false, w, p + 1);
    else if (cmd == 's' && (w == 'b' || w == 'w' || w == 'l'))
        cmd_scope(true, w, p + 1);
    else if (cmd == 'c')
        toggle_data_cache();
    else if (cmd == 'f')
        flush_caches();
    else if (cmd == '?')
        mon_print_help();
    else if (cmd == 'q') {
        st->quit_requested = true;
    } else {
        e68Println("Unknown command. Type '?' for help.");
        return false;
    }
    return true;
}
