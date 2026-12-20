#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include <machine.h>
#include <stdio.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "debug.h"
#include "asm.h"

#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "rosco_rtc_ee.h"
#include "rosco_ds18b20.h"
#include "rosco_io_irq.h"
#include "rosco_parallel.h"

#include "bus.h"
#include "term.h"
#include "i2c.h"
#include "irq.h"
#include "rosco_delay.h"
#include "rosco_i2c.h"
#include "sdload.h"
#include "disasm.h"
#include "partest.h"
#include "logger.h"
#include "kermit_rx.h"
#include "vidmode.h"
#include "boot_nvram.h"
#include "serial_con.h"

#define LINE_BUF_SIZE 256
static char readline_buf[LINE_BUF_SIZE];

uint32_t last_load_addr = 0x00028000UL; /* Default _LOAD_ADDRESS */
uint32_t last_load_len  = 0;

static void cmd_peek(char width, char *args) {
    uint32_t addr;
    if (!parse_hex(&args, &addr)) {
        e68Println("Usage: rb/rw/rl <addr>");
        return;
    }
    e68Print("0x"); print_hex32(addr); e68Print(" -> ");
    if (width == 'b') {
        uint8_t v = 0;
        if (safe_read8(addr, &v)) { e68Print("0x"); print_hex8(v); }
        else e68Print("[BUS ERROR]");
    } else if (width == 'w') {
        uint16_t v = 0;
        if (safe_read16(addr, &v)) { e68Print("0x"); print_hex16(v); }
        else e68Print("[BUS ERROR]");
    } else {
        uint32_t v = 0;
        if (safe_read32(addr, &v)) { e68Print("0x"); print_hex32(v); }
        else e68Print("[BUS ERROR]");
    }
    e68Println("");
}

static void cmd_poke(char width, char *args) {
    uint32_t addr, val;
    if (!parse_hex(&args, &addr) || !parse_hex(&args, &val)) {
        e68Println("Usage: wb/ww/wl <addr> <val>");
        return;
    }
    bool ok = (width == 'b') ? safe_write8(addr, (uint8_t)val) :
              (width == 'w') ? safe_write16(addr, (uint16_t)val) :
                               safe_write32(addr, val);
    if (!ok) {
        e68Print("[BUS ERROR] writing to 0x"); print_hex32(addr); e68Println("");
        return;
    }
    e68Print("Wrote 0x");
    if (width == 'b') print_hex8((uint8_t)val);
    else if (width == 'w') print_hex16((uint16_t)val);
    else print_hex32(val);
    e68Print(" to 0x"); print_hex32(addr); e68Println("");
}

static void cmd_dump(char width, char *args, uint32_t *last_addr) {
    uint32_t addr = *last_addr, len = 0x80;
    if (parse_hex(&args, &addr)) parse_hex(&args, &len);
    if (len == 0) len = 0x10;

    uint32_t end_addr = addr + len;
    while (addr < end_addr) {
        e68Print("0x"); print_hex32(addr); e68Print(": ");
        if (width == 'b') {
            for (uint32_t i = 0; i < 16; i++) {
                uint8_t v = 0;
                if (addr + i >= end_addr) e68Print("   ");
                else { if (safe_read8(addr + i, &v)) print_hex8(v); else e68Print("XX"); print_char(' '); }
                if (i == 7) print_char(' ');
            }
        } else if (width == 'w') {
            for (uint32_t i = 0; i < 16; i += 2) {
                uint16_t v = 0;
                if (addr + i >= end_addr) e68Print("     ");
                else { if (safe_read16(addr + i, &v)) print_hex16(v); else e68Print("XXXX"); print_char(' '); }
            }
        } else {
            for (uint32_t i = 0; i < 16; i += 4) {
                uint32_t v = 0;
                if (addr + i >= end_addr) e68Print("         ");
                else { if (safe_read32(addr + i, &v)) print_hex32(v); else e68Print("XXXXXXXX"); print_char(' '); }
            }
        }
        e68Print(" |");
        for (uint32_t i = 0; i < 16 && (addr + i < end_addr); i++) {
            uint8_t c = 0;
            if (safe_read8(addr + i, &c)) print_char((c >= 32 && c <= 126) ? (char)c : '.');
            else print_char('!');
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
    e68Print("Looping at 0x"); print_hex32(addr); e68Println(" (press any key to stop)...");
    while (!mcCheckchar()) {
        bool ok;
        if (is_write) {
            ok = (width == 'b') ? safe_write8(addr, (uint8_t)val) :
                 (width == 'w') ? safe_write16(addr, (uint16_t)val) : safe_write32(addr, val);
        } else {
            uint8_t b; uint16_t w; uint32_t l;
            ok = (width == 'b') ? safe_read8(addr, &b) :
                 (width == 'w') ? safe_read16(addr, &w) : safe_read32(addr, &l);
        }
        if (!ok) { e68Println("[BUS ERROR] Stopped."); return; }
    }
    (void)mcReadchar();
    e68Println("Loop stopped.");
}

static void cmd_ram_test(char *args) {
#if 0
    uint32_t start, len;
    if (!parse_hex(&args, &start) || !parse_hex(&args, &len) || len == 0) {
        e68Println("Usage: test <start_addr> <byte_len>");
        return;
    }
    uint16_t saved_sr = 0;
    __asm__ volatile ("move.w %%sr, %0" : "=d" (saved_sr));
    uint16_t mask_sr = (uint16_t)((saved_sr & 0xF8FF) | 0x0700);
    __asm__ volatile ("move.w %0, %%sr" : : "d" (mask_sr) : "cc");

    uint32_t saved_cacr = get_cacr();
    set_cacr((saved_cacr & ~(1 << 8)) | (1 << 11));
    e68Println("Running Walking-1/0 & Address RAM test...");

    for (int bit = 0; bit < 32; bit++) {
        uint32_t p1 = (1UL << bit), p0 = ~p1, rb = 0;
        if (!safe_write32(start, p1) || !safe_read32(start, &rb) || rb != p1 ||
            !safe_write32(start, p0) || !safe_read32(start, &rb) || rb != p0) {
            e68Print("FAIL bit test at 0x"); print_hex32(start); e68Println("");
            set_cacr(saved_cacr | (1 << 11));
	    __asm__ volatile ("move.w %0, %%sr" : : "d" (saved_sr) : "cc");
            return;
        }
    }
    for (uint32_t off = 0; off < len; off += 4) {
        if (!safe_write32(start + off, start + off)) {
            e68Print("BUS ERROR writing 0x"); print_hex32(start + off); e68Println("");
            set_cacr(saved_cacr | (1 << 11));
	    __asm__ volatile ("move.w %0, %%sr" : : "d" (saved_sr) : "cc");
            return;
        }
    }
    for (uint32_t off = 0; off < len; off += 4) {
        uint32_t a = start + off, v = 0;
        if (!safe_read32(a, &v) || v != a || !safe_write32(a, ~a) || !safe_read32(a, &v) || v != ~a) {
            e68Print("FAIL address verify at 0x"); print_hex32(a); e68Println("");
            set_cacr(saved_cacr | (1 << 11));
	    __asm__ volatile ("move.w %0, %%sr" : : "d" (saved_sr) : "cc");
            return;
        }
    }
    e68Println("RAM TEST PASSED!");
    set_cacr(saved_cacr | (1 << 11));
    __asm__ volatile ("move.w %0, %%sr" : : "d" (saved_sr) : "cc");
#else
	args=args;
#endif
}

static void cmd_blink(char *args) {
    uint32_t addr, ms = 250; /* Default 250 ms */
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
    if (!parse_hex(&args, &addr)) { e68Println("Usage: watch <addr> [mask]"); return; }
    parse_hex(&args, &mask);

    uint8_t raw = 0;
    if (!safe_read8(addr, &raw)) { e68Println("[BUS ERROR] Cannot read initial state."); return; }
    uint8_t last_val = (uint8_t)(raw & mask);

    e68Print("Watching 0x"); print_hex32(addr); e68Print(" mask 0x"); print_hex8((uint8_t)mask);
    e68Print(" (initial: 0x"); print_hex8(last_val); e68Println(") - press any key to stop...");

    while (!mcCheckchar()) {
        if (!safe_read8(addr, &raw)) { e68Println("[BUS ERROR] Stopped."); return; }
        uint8_t val = (uint8_t)(raw & mask);
        if (val != last_val) {
            e68Print("  0x"); print_hex8(last_val); e68Print(" -> 0x"); print_hex8(val); e68Print("  [");
            for (int b = 7; b >= 0; b--) print_char((val & (1 << b)) ? '1' : '0');
            e68Println("]");
            last_val = val;
        }
    }
    (void)mcReadchar();
    e68Println("Watch stopped.");
}

static void cmd_scan(char *args) {
    uint32_t start, end, step = 0x10000; /* Default 64KB step */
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

    if (found == 0) {
        e68Println("No active addresses found (all returned BERR).");
    } else {
        e68Println("Scan complete.");
    }
}

static void cmd_go(char *args) {
    uint32_t addr = last_load_addr; /* Default: last loaded/staged address (or 0x00028000) */
    char *trimmed = skip_spaces(args);

    if (*trimmed != '\0') {
        if (!parse_hex(&trimmed, &addr)) {
            e68Print("Usage: go [hex_addr]  (default 0x");
            print_hex32(last_load_addr);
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

    void (*entry)(void) = (void (*)(void))addr;
    entry();

    e68Println("Returned to monitor.");
}

void cmd_disasm(char *args, uint32_t *last_addr) {
    uint32_t addr  = *last_addr;
    uint32_t count = 16;

    if (parse_hex(&args, &addr)) {
        parse_hex(&args, &count);
    }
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
        /* Call your existing single-instruction decoder here, advancing addr */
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
        e68Println("Usage: bootcfg mode <0-4> | con <A|V|S> | boot <S|M|R|E|C> | file </NAME.BIN> | auto <0|1> | reset");
        return;
    }

    if (strncmp(p, "mode", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        if (*v >= '0' && *v <= '4') {
            cfg.vid_mode = *v;
        } else {
            e68Println("Error: mode must be 0..4");
            return;
        }
    } else if (strncmp(p, "con", 3) == 0 && (p[3] == ' ' || p[3] == '\t')) {
        char *v = skip_spaces(p + 3);
        char c = (char)((*v >= 'a' && *v <= 'z') ? (*v - 32) : *v);
        if (c == 'A' || c == 'V' || c == 'S') {
            cfg.con_mode = c;
        } else {
            e68Println("Error: con must be A (Auto), V (VGA), or S (Serial)");
            return;
        }
    } else if (strncmp(p, "boot", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        char c = (char)((*v >= 'a' && *v <= 'z') ? (*v - 32) : *v);
        if (c == 'S' || c == 'M' || c == 'R' || c == 'E' || c == 'C') {
            cfg.boot_sel = c;
        } else {
            e68Println("Error: boot target must be S, M, R, E, or C");
            return;
        }
    } else if (strncmp(p, "file", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        char *v = skip_spaces(p + 4);
        if (*v == '\0') {
            e68Println("Error: specify filename (e.g. bootcfg file /EXPTEST.BIN)");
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
        if (*v == '0' || *v == '1') {
            cfg.auto_save = (uint8_t)(*v - '0');
        } else {
            e68Println("Error: auto must be 0 or 1");
            return;
        }
    } else if (strncmp(p, "reset", 5) == 0) {
        boot_nvram_defaults(&cfg);
    } else {
        e68Println("Usage: bootcfg mode <0-4> | con <A|V|S> | boot <S|M|R|E|C> | file </NAME.BIN> | auto <0|1> | reset");
        return;
    }

    if (boot_nvram_save(&cfg)) {
        e68Println("Saved boot settings to DS1307 NVRAM.");
    } else {
        e68Println("[ERR] DS1307 RTC not detected on I2C bus.");
    }
}

static void print_help(void) {
    e68Println("\r\n--- rosco_m68k Pro (68030) Monitor ---");
    e68Println("  dis [addr] [lines]     - Disassemble 68000/68030 code");
    e68Println("  asm [addr]             - Interactive 68000/68030 single-line assembler");
    e68Println("  rb/rw/rl <addr>        - Safe Read");
    e68Println("  wb/ww/wl <addr> <val>  - Safe Write");
    e68Println("  db/dw/dl [addr] [len]  - Dump (XX = BERR)");
    e68Println("  lb/lw/ll <addr>        - Scope Read Loop");
    e68Println("  sb/sw/sl <addr> <val>  - Scope Write Loop");
    e68Println("  test <addr> <len>      - RAM Test");
    e68Println("  blink <addr> [speed]   - Blink LEDs (0x55/0xAA toggle)");
    e68Println("  watch <addr> [mask]    - Watch byte changes (binary + hex)");
    e68Println("  scan <start> <end> [s] - Scan bus for active addresses");
    e68Println("  pldtest                - Test ATF22V10C I/O board");
    e68Println("  partest [ms]           - Test 74HCT574 out & 74HCT541 in ports");
    e68Println("  bits <addr> [val]      - Interactive 0-7 bit toggler");
    e68Println("  i2cscan / i2cr / i2cw  - I2C Scan / Read / Write");
    e68Println("  rtc [YY MM DD HH MM SS]- Read/Set DS1307 RTC (0x68)");
    e68Println("  ee24 <addr16> [val]    - Read/Write 24C32 EEPROM (0x50)");
    e68Println("  temp / owid            - Read DS18B20 temp / 64-bit ROM ID");
    e68Println("  irqtest [2|3|5|6]      - Test JP3 IRQ with DS1307 1Hz SQW");
    e68Println("  btnirq                 - Debounced button interrupt on IRQ3");
    e68Println("  logger                 - Run data logger (RTC/EEPROM/1-Wire/Parallel)");
//    e68Println("  load <file> [addr]     - Load SD file to RAM (default 0x00028000)");
    e68Println("  save <file> <start> <end|+len> - Save memory region to SD card");
//    e68Println("  rx [addr]              - Receive binary via E-Kermit to RAM (def 0x80000)");
//    e68Println("  rxs [addr]             - Receive binary via E-Kermit and auto-save to SD");
    e68Println("  load <file> [addr] | run <file> - Load from SD (or load & run)");
    e68Println("  rx | rxs | rxg                  - Kermit recv to RAM, SD, or SD & run");
    e68Println("  go [addr]              - Execute code at addr (def last loaded/staged)");
    e68Println("  reg [reg] [val]        - View or set CPU regs (d0-d7, a0-a7, pc, sr, etc.)");
    e68Println("  bp [addr]              - Set or list TRAP #12 software breakpoints");
    e68Println("  bc [addr]              - Clear one or all breakpoints");
    e68Println("  sym [filter]           - List rosco_m68k hardware & firmware symbols");
    e68Println("  mode [1 - 4]           - Select vide mode (defaults to  menu)");
    e68Println("  bootcfg [subcmd]   View/set DS1307 boot NVRAM (mode|con|boot|file|auto|reset)");
    e68Println("  con [serial|vga]       - Route console output to serial or Xosera VGA");
    e68Println("  c / f / cls / q / ?    - Cache/Flush/Cls/Quit/Help\r\n");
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
        if (ch >= '0' && ch <= '7') {
            val ^= (uint8_t)(1U << (ch - '0'));
        } else if (ch == 'c' || ch == 'C') {
            val = 0x00;
        } else if (ch == 's' || ch == 'S') {
            val = 0xFF;
        } else if (ch == 'q' || ch == 'Q' || ch == 27 || ch == '\r' || ch == '\n') {
            break;
        }
    }
    e68Println("\r\nBit control exited.");
}

void kmain(void) {
    uint32_t current_addr = 0x00F00000;
    rdelay_calibrate();
//    ri2c_init();
	debug_init();


        uint32_t zero_cacr = 0;
        __asm__ volatile ("movec %0, %%cacr" : : "d"(zero_cacr));

        rdelay_calibrate();
    
        rdelay_ms(500);//
//        RED_LED_ON();
#if 0
        uint8_t rom[80];
        int16_t temp_tenths = 0;
        uint16_t saved_sr;
        __asm__ volatile ("move.w %%sr, %0\n\tori.w #0x0700, %%sr" : "=d"(saved_sr) : : "cc");
        bool rom_ok  = ds18b20_read_rom(rom);
        bool temp_ok = ds18b20_read_temp_tenths(&temp_tenths);
        __asm__ volatile ("move.w %0, %%sr" : : "d"(saved_sr) : "cc");
        printf("\r\n======================================================\r\n");
        printf(" rosco_m68k Classic v2 (68030) Multi-Bus Data Logger\r\n");
        printf("======================================================\r\n");
        printf("Clock scale: %lu (x16)\r\n", rdelay_scale_x16);

        if (rom_ok) {
            printf("1-Wire DS18B20 ROM: %02X %02X %02X %02X %02X %02X %02X %02X [CRC OK]\r\n",
                   *(rom + 0), *(rom + 1), *(rom + 2), *(rom + 3),
                   *(rom + 4), *(rom + 5), *(rom + 6), *(rom + 7));
        } else {
            printf("1-Wire DS18B20: Not detected on Pin 23\r\n");
        }

        if (temp_ok) {
            int16_t whole = (int16_t)(temp_tenths / 10);
            int16_t frac  = (int16_t)(temp_tenths < 0 ? -(temp_tenths % 10) : (temp_tenths % 10));
            printf("1-Wire DS18B20 Temp: %d.%d C\r\n", whole, frac);
        } else {
            printf("1-Wire DS18B20 Temp: Read failed\r\n");
        }

        ri2c_init();
        rpar_init();
        uint8_t sw_init = rpar_read_a();
        rpar_write_a(sw_init);
        printf("Parallel Port A   : Initial Switches IN_A = 0x%02X\r\n", sw_init);
    //    uint8_t rom[ROM_BUF_LEN];
        if (ds18b20_read_rom(rom)) {
            printf("1-Wire DS18B20 ROM: %02X %02X %02X %02X %02X %02X %02X %02X [CRC OK]\r\n",
                   *(rom + 0), *(rom + 1), *(rom + 2), *(rom + 3),
                   *(rom + 4), *(rom + 5), *(rom + 6), *(rom + 7));
        } else {
            printf("1-Wire DS18B20: Not detected on Pin 23\r\n");
        }
#endif

	
    e68SetDisplayOpt(E68K_DISPLAY_PROMPT_OFF);
    e68SetEcho(true);
    print_help();
    while (1) {
        e68Print("030> ");
//        uint16_t len = e68ReadlnStr(readline_buf);
        uint16_t len = mon_readline(readline_buf, sizeof(readline_buf));
        if (len >= LINE_BUF_SIZE) len = LINE_BUF_SIZE - 1;
        readline_buf[len] = '\0';
        char *p = skip_spaces(readline_buf);
        if (*p == '\0') continue;

        if (strncmp(p, "cls", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
            e68ClearScr();
            continue;
        }
        if (strncmp(p, "test", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' ')) {
            cmd_ram_test(p + 4);
            continue;
        }
        if (strncmp(p, "blink", 5) == 0 && (*(p + 5) == '\0' || *(p + 5) == ' ')) {
            cmd_blink(p + 5);
            continue;
        }
        if (strncmp(p, "bits", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' ')) {
            cmd_bits(p + 4);
            continue;
        }
        if (strncmp(p, "watch", 5) == 0 && (*(p + 5) == '\0' || *(p + 5) == ' ')) {
            cmd_watch(p + 5);
            continue;
        }
        if (strncmp(p, "scan", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' ')) {
            cmd_scan(p + 4);
            continue;
        }
        if (strncmp(p, "go", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' ')) {
            cmd_go(p + 2);
            continue;
        }
	if (strncmp(p, "load", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' ')) {
	    cmd_load(p + 4);
	    continue;
	} 
        if (strncmp(p, "save", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' ')) {
            cmd_save(p + 4);
            continue;
        }
        if (strncmp(p, "run", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
            char *fname = skip_spaces(p + 3);
            if (*fname == '\0') {
                e68Println("Usage: run <filename>");
            } else if (load_sd_binary(fname, 0x00080000UL)) {
                char go_arg[12] = "80000";
                cmd_go(go_arg);
            }
            continue;
        }
        if (strncmp(p, "rxs", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
            cmd_rx(p + 3, true);
            continue;
        }
        if (strncmp(p, "rxg", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
            cmd_rx(p + 3, true);
            char go_arg[12] = "80000";
            cmd_go(go_arg);
            continue;
        }
	if (strncmp(p, "dis", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
	    cmd_disasm(p + 3, &current_addr);
	    continue;
	}
	if (strncmp(p, "asm", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
	    cmd_asm(p + 3, &current_addr);
	    continue;
	}
	if (strncmp(p, "partest", 7) == 0 && (*(p + 7) == '\0' || *(p + 7) == ' ')) {
	    cmd_partest(p + 7);
	    continue;
	}
	if (strcmp(p, "logger") == 0) {
    	    cmd_logger();
	    continue;
	}
	if (strncmp(p, "mode", 4) == 0 && (p[4] == '\0' || p[4] == ' ' || p[4] == '\t')) {
	    cmd_mode(p + 4);
	    continue;
	}
        if (strncmp(p, "bootcfg", 7) == 0 && (p[7] == '\0' || p[7] == ' ' || p[7] == '\t')) {
            cmd_bootcfg(p + 7);
            continue;
        }
        if (strncmp(p, "con", 3) == 0 && (p[3] == '\0' || p[3] == ' ' || p[3] == '\t')) {
            const char *arg = p + 3;
            while (*arg == ' ' || *arg == '\t') arg++;
            if (strcmp(arg, "serial") == 0 || strcmp(arg, "s") == 0) {
                serial_con_enable();
                e68Println("Console routed to DUART Channel A (serial).");
	    } else if (strcmp(arg, "vga") == 0 || strcmp(arg, "v") == 0) {
	        if (serial_con_restore()) {
	            e68Println("Console restored to Xosera VGA.");
	        } else {
	            e68Println("Xosera not detected; staying on serial console.");
	        }
	    }
            continue;
        }
	if (strncmp(p, "pldtest", 7) == 0 && (*(p + 7) == '\0' || *(p + 7) == ' ')) { if (check_exp_board()) cmd_pldtest(); continue; }
	if (strncmp(p, "i2cscan", 7) == 0 && (*(p + 7) == '\0' || *(p + 7) == ' ')) { if (check_exp_board()) cmd_i2cscan(); continue; }
	if (strncmp(p, "i2cr", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' '))    { if (check_exp_board()) cmd_i2cr(p + 4); continue; }
	if (strncmp(p, "i2cw", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' '))    { if (check_exp_board()) cmd_i2cw(p + 4); continue; }
	if (strncmp(p, "rtc", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' '))     { if (check_exp_board()) cmd_rtc(p + 3); continue; }
	if (strncmp(p, "ee24", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' '))    { if (check_exp_board()) cmd_ee24(p + 4); continue; }
	if (strncmp(p, "temp", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' '))    { if (check_exp_board()) cmd_temp(); continue; }
	if (strncmp(p, "owid", 4) == 0 && (*(p + 4) == '\0' || *(p + 4) == ' '))    { if (check_exp_board()) cmd_owid(); continue; }
	if (strncmp(p, "irqtest", 7) == 0 && (*(p + 7) == '\0' || *(p + 7) == ' ')) { if (check_exp_board()) cmd_irqtest(p + 7); continue; }
	if (strncmp(p, "btnirq", 6) == 0 && (*(p + 6) == '\0' || *(p + 6) == ' '))  { if (check_exp_board()) cmd_btnirq(); continue; }

	if (strncmp(p, "reg", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) { cmd_regs(p + 3); continue; }
	if (strncmp(p, "bp", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' '))  { cmd_bp(p + 2); continue; }
	if (strncmp(p, "bc", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' '))  { cmd_bpclear(p + 2); continue; }
	if (strncmp(p, "sym", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) { cmd_syms(p + 3); continue; }

        char cmd = (char)tolower((unsigned char)*p++);
        char w = (char)tolower((unsigned char)*p);

        if (cmd == 'r' && (w == 'b' || w == 'w' || w == 'l')) cmd_peek(w, p + 1);
        else if (cmd == 'w' && (w == 'b' || w == 'w' || w == 'l')) cmd_poke(w, p + 1);
        else if (cmd == 'd' && (w == 'b' || w == 'w' || w == 'l')) cmd_dump(w, p + 1, &current_addr);
        else if (cmd == 'd' && (*p == '\0' || *p == ' ')) cmd_dump('b', p, &current_addr);
        else if (cmd == 'l' && (w == 'b' || w == 'w' || w == 'l')) cmd_scope(false, w, p + 1);
        else if (cmd == 's' && (w == 'b' || w == 'w' || w == 'l')) cmd_scope(true, w, p + 1);
        else if (cmd == 'c') toggle_data_cache();
        else if (cmd == 'f') flush_caches();
        else if (cmd == '?') print_help();
        else if (cmd == 'q') { e68Println("Exiting..."); break; }
        else e68Println("Unknown command. Type '?' for help.");
    }
}
