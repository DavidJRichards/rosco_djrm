#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "debug.h"
#include "disasm.h"

#define MAX_BREAKPOINTS   8
#define BP_TRAP_OPCODE     0x4E4CU        /* TRAP #12 (leaves firmware TRAP #13/#14/#15 untouched!) */
#define BP_TRAP_VEC_ADDR   0x000000B0UL   /* Vector 44 = 32 + 12 */

typedef struct {
    uint32_t addr;
    uint16_t orig_opcode;
    bool     active;
} breakpoint_t;

static breakpoint_t bp_table[MAX_BREAKPOINTS];
static uint32_t saved_trap12_vec = 0;
m68k_regs_t g_regs;

static void print_str(const char *s) {
    while (*s) {
        print_char(*s++);
    }
}

static bool str_contains(const char *haystack, const char *needle) {
    if (*needle == '\0') return true;
    for (const char *h = haystack; *h; h++) {
        const char *p1 = h;
        const char *p2 = needle;
        while (*p1 && *p2 && *p1 == *p2) {
            p1++;
            p2++;
        }
        if (*p2 == '\0') return true;
    }
    return false;
}

static void print_reg_pair(const char *label, uint32_t val) {
    print_str(label);
    print_hex32(val);
}

static void print_sr_flags(uint16_t sr) {
    e68Print(" [T=");
    print_char((sr & 0x8000U) ? '1' : '0');
    e68Print(" S=");
    print_char((sr & 0x2000U) ? '1' : '0');
    e68Print(" I=");
    print_char('0' + (char)((sr >> 8) & 0x07U));
    print_char(' ');
    print_char((sr & 0x0010U) ? 'X' : '-');
    print_char((sr & 0x0008U) ? 'N' : '-');
    print_char((sr & 0x0004U) ? 'Z' : '-');
    print_char((sr & 0x0002U) ? 'V' : '-');
    print_char((sr & 0x0001U) ? 'C' : '-');
    print_char(']');
}

static void print_all_regs(void) {
    if (!g_regs.valid) {
        /* Capture live snapshot if no breakpoint has fired yet */
        __asm__ volatile (
            "movem.l %%d0-%%d7/%%a0-%%a7, %0\n\t"
            "move.w  %%sr, %1\n\t"
            "movec   %%cacr, %%d0\n\t"
            "move.l  %%d0, %2\n\t"
            "movec   %%vbr, %%d0\n\t"
            "move.l  %%d0, %3\n\t"
            "movec   %%usp, %%a0\n\t"
            "move.l  %%a0, %4\n\t"
            : "=m"(g_regs.d[0]), "=m"(g_regs.sr), "=m"(g_regs.cacr),
              "=m"(g_regs.vbr), "=m"(g_regs.usp)
            :
            : "d0", "a0", "memory"
        );
    }

    for (int i = 0; i < 4; i++) {
        char lbl[8] = "  D0: ";
        lbl[3] = (char)('0' + i);
        print_reg_pair(lbl, g_regs.d[i]);
        lbl[3] = (char)('4' + i);
        print_reg_pair(lbl, g_regs.d[i + 4]);
        lbl[2] = 'A';
        lbl[3] = (char)('0' + i);
        print_reg_pair(lbl, g_regs.a[i]);
        lbl[3] = (char)('4' + i);
        print_reg_pair(lbl, g_regs.a[i + 4]);
        e68Println("");
    }

    e68Print("  PC: "); print_hex32(g_regs.pc);
    e68Print("  USP: "); print_hex32(g_regs.usp);
    e68Print("  SR: "); print_hex16(g_regs.sr);
    print_sr_flags(g_regs.sr);
    e68Println("");

    e68Print("  CACR: "); print_hex32(g_regs.cacr);
    e68Print("  VBR: "); print_hex32(g_regs.vbr);
    e68Println("");
}

/* Called from naked TRAP #12 assembly stub after saving D0-D7/A0-A7 */
#define TRACE_VEC_ADDR    0x00000024UL  /* Vector 9: 68030 Hardware Trace Exception */

static bool step_mode = false;

static void debug_interactive_prompt(void) {
    char line[80];
    uint32_t cur_addr = g_regs.pc;

    e68Println("Paused. Commands: c(ont) | s(tep) | reg | dis | db/dl | bp/bc | q(uit)");

    while (true) {
        e68Print("bp> ");
//        e68ReadlnStr(line);
	mon_readline(line, sizeof(line));
        char *p = skip_spaces(line);
        if (*p == '\0') continue;

        if (strcmp(p, "c") == 0 || strcmp(p, "cont") == 0) {
            g_regs.sr &= (uint16_t)~0x8000U; /* Clear Trace bit T0 */
            step_mode = false;
            return;
        }
        if (strcmp(p, "s") == 0 || strcmp(p, "step") == 0) {
            g_regs.sr |= 0x8000U;            /* Set 68030 hardware Trace bit T0 */
            step_mode = true;
            return;
        }
        if (strcmp(p, "q") == 0 || strcmp(p, "abort") == 0) {
            g_regs.sr &= (uint16_t)~0x8000U;
            step_mode = false;
            e68Println("Aborting target routine...");
            /* Force target PC to return cleanly to monitor */
            extern void kmain(void);
            g_regs.pc = (uint32_t)(uintptr_t)kmain;
            return;
        }
        if (strncmp(p, "reg", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
            cmd_regs(p + 3);
            continue;
        }
        if (strncmp(p, "dis", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
            if (*skip_spaces(p + 3) == '\0') cur_addr = g_regs.pc;
            cmd_disasm(p + 3, &cur_addr);
            continue;
        }
        if (strncmp(p, "bp", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' ')) {
            cmd_bp(p + 2);
            continue;
        }
        if (strncmp(p, "bc", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' ')) {
            cmd_bpclear(p + 2);
            continue;
        }
        if (strncmp(p, "sym", 3) == 0 && (*(p + 3) == '\0' || *(p + 3) == ' ')) {
            cmd_syms(p + 3);
            continue;
        }
        if (strncmp(p, "db", 2) == 0 && (*(p + 2) == '\0' || *(p + 2) == ' ')) {
            uint32_t addr = cur_addr, len = 64;
            char *a = p + 2;
            if (parse_hex(&a, &addr)) parse_hex(&a, &len);
            for (uint32_t off = 0; off < len; off += 16) {
                e68Print("0x"); print_hex32(addr + off); e68Print(": ");
                for (uint32_t b = 0; b < 16 && (off + b) < len; b++) {
                    uint8_t val = 0;
                    if (safe_read8(addr + off + b, &val)) print_hex8(val);
                    else e68Print("??");
                    print_char(' ');
                }
                e68Println("");
            }
            cur_addr = addr + len;
            continue;
        }
        e68Println("Unknown bp> command. Use: c, s, reg, dis, db, bp, bc, sym, q");
    }
}

static void disasm_current_pc(uint32_t pc) {
    char arg_buf[16];
    const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) {
        arg_buf[i] = hex[(pc >> ((7 - i) * 4)) & 0x0FU];
    }
    arg_buf[8]  = ' ';
    arg_buf[9]  = '1';
    arg_buf[10] = '\0';

    uint32_t tmp_pc = pc;
    cmd_disasm(arg_buf, &tmp_pc);
}

void on_trap12_hit(void) {
    /* 68030 Format $0 stack frame on SSP: [0]=SR (16), [2]=PC (32), [6]=Fmt/Vec (16) */
    uint8_t *sp = (uint8_t *)(uintptr_t)g_regs.a[7];
    g_regs.sr = (uint16_t)(((uint16_t)sp[0] << 8) | sp[1]);
    uint32_t exc_pc = ((uint32_t)sp[2] << 24) | ((uint32_t)sp[3] << 16) |
                      ((uint32_t)sp[4] << 8)  |  (uint32_t)sp[5];
    uint16_t fmt_vec = (uint16_t)(((uint16_t)sp[6] << 8) | sp[7]);
    uint16_t vec_offset = fmt_vec & 0x0FFFU;

    g_regs.a[7] += 8UL; /* Unwind 8-byte 68030 Format $0 exception frame */
    g_regs.valid = 1;

    __asm__ volatile (
        "movec %%cacr, %0\n\t"
        "movec %%vbr,  %1\n\t"
        "movec %%usp,  %2\n\t"
        : "=d"(g_regs.cacr), "=d"(g_regs.vbr), "=a"(g_regs.usp)
    );

    if (vec_offset == TRACE_VEC_ADDR) {
        /* 68030 Hardware Trace single-step exception */
        g_regs.pc = exc_pc;
        e68Print("\r\n*** STEP at 0x");
        print_hex32(g_regs.pc);
        e68Println(" ***");
        print_all_regs();
	disasm_current_pc(g_regs.pc);
        debug_interactive_prompt();
        return;
    }

    /* Check if TRAP #12 came from a software breakpoint in bp_table */
    uint32_t bp_addr = exc_pc - 2UL;
    bool was_bp = false;
    for (int i = 0; i < MAX_BREAKPOINTS; i++) {
        if (bp_table[i].active && bp_table[i].addr == bp_addr) {
            (void)safe_write16(bp_table[i].addr, bp_table[i].orig_opcode);
            bp_table[i].active = false;
            was_bp = true;
            break;
        }
    }

    g_regs.pc = was_bp ? bp_addr : exc_pc;
    flush_caches();

    e68Print(was_bp ? "\r\n*** BREAKPOINT HIT at 0x" : "\r\n*** TRAP #12 HIT at 0x");
    print_hex32(g_regs.pc);
    e68Println(" ***");
    print_all_regs();
    disasm_current_pc(g_regs.pc);
    debug_interactive_prompt();
}

extern void trap12_isr(void);

__asm__ (
    ".text\n\t"
    ".align 2\n\t"
    "trap12_isr:\n\t"
    "movem.l %d0-%d7/%a0-%a7, g_regs\n\t"
    "jsr     on_trap12_hit\n\t"
    "movea.l g_regs+60, %sp\n\t"
    "clr.w   -(%sp)\n\t"
    "move.l  g_regs+68, -(%sp)\n\t"
    "move.w  g_regs+80, -(%sp)\n\t"
    "movem.l g_regs, %d0-%d7/%a0-%a6\n\t"
    "rte\n\t"
);

void debug_init(void) {
    memset(bp_table, 0, sizeof(bp_table));
    memset(&g_regs, 0, sizeof(g_regs));

    uint32_t vbr = 0;
    __asm__ volatile ("movec %%vbr, %0" : "=d"(vbr));

    /* Hook both Vector 44 (TRAP #12) and Vector 9 (68030 Hardware Trace Single-Step) */
    volatile uint32_t *vec_trap12 = (volatile uint32_t *)(uintptr_t)(vbr + BP_TRAP_VEC_ADDR);
    volatile uint32_t *vec_trace  = (volatile uint32_t *)(uintptr_t)(vbr + TRACE_VEC_ADDR);
    saved_trap12_vec = *vec_trap12;
    *vec_trap12 = (uint32_t)(uintptr_t)trap12_isr;
    *vec_trace  = (uint32_t)(uintptr_t)trap12_isr;
}

// cut
typedef struct {
    const char *name;
    uint32_t    addr;
    const char *desc;
} rosco_sym_t;

static const rosco_sym_t rosco_syms[] = {
    /* rosco_m68k Firmware / BIOS Data Area (BDA) */
    { "_SYS_VECTORS",   0x00000000UL, "68030 Exception Vector Table (1KB)" },
    { "_TIMER_100HZ",   0x0000040CUL, "Firmware 100Hz System Tick Counter (32-bit)" },
    { "_CPU_INFO",      0x00000414UL, "Firmware CPU Type & Speed Info" },
    { "_EFP_TABLE",     0x00000420UL, "Extension Function Pointer Table" },
    { "_LOAD_ADDRESS",  0x00028000UL, "Standard roscode1.bin RAM Load Address" },
    { "_ROM_BASE",      0x00E00000UL, "Onboard Firmware Flash ROM Base" },
    { "_EMUTOS_BASE",   0x00E10000UL, "EmuTOS ROM Entry / Image Base" },

    /* Onboard MC68681 / XR68C681 DUART ($F00001..$F0001F) */
    { "DUART_BASE",     0x00F00001UL, "MC68681 / XR68C681 DUART Base" },
    { "DUART_SRA",      0x00F00003UL, "DUART Channel A Status Register" },
    { "DUART_TBA",      0x00F00007UL, "DUART Channel A Tx Holding Register" },
    { "DUART_RBA",      0x00F00007UL, "DUART Channel A Rx Holding Register" },
    { "DUART_ISR",      0x00F0000BUL, "DUART Interrupt Status Register" },
    { "DUART_IMR",      0x00F0000BUL, "DUART Interrupt Mask Register" },
    { "DUART_IVR",      0x00F00019UL, "DUART Interrupt Vector Register" },
    { "DUART_OPR_SET",  0x00F0001DUL, "DUART Output Port Bit Set (0x08=Red LED)" },
    { "DUART_OPR_CLR",  0x00F0001FUL, "DUART Output Port Bit Clear" },

    /* Custom Dual-PLD Expansion Board ($F00043..$F00057) */
    { "PLD1_SER_IO",    0x00F00043UL, "PLD1 Serial: Bit0=SDA, Bit1=SCL, Bit2=OW_DQ" },
    { "PLD1_BTN_RD",    0x00F0004DUL, "PLD1 Input: Bit1=Button (Active Low)" },
    { "PLD1_OW_RD",     0x00F0004FUL, "PLD1 Input: Bit0=SDA_LATCH, Bit1=OW_DQ" },
    { "PAR_IN_A",       0x00F00051UL, "PLD2 Port A In  (74HCT541 #1 Switches)" },
    { "PAR_OUT_A",      0x00F00053UL, "PLD2 Port A Out (74HCT574 #1 LEDs)" },
    { "PAR_IN_B",       0x00F00055UL, "PLD2 Port B In  (74HCT541 #2)" },
    { "PAR_OUT_B",      0x00F00057UL, "PLD2 Port B Out (74HCT574 #2)" }
};

#define NUM_ROSCO_SYMS (sizeof(rosco_syms) / sizeof(rosco_syms[0]))

bool lookup_rosco_symbol(const char *name, uint32_t *val_out) {
    for (size_t i = 0; i < NUM_ROSCO_SYMS; i++) {
        if (strcmp(name, rosco_syms[i].name) == 0) {
            *val_out = rosco_syms[i].addr;
            return true;
        }
    }
    return false;
}

const char *lookup_rosco_addr(uint32_t addr) {
    for (size_t i = 0; i < NUM_ROSCO_SYMS; i++) {
        if (rosco_syms[i].addr == addr) {
            return rosco_syms[i].name;
        }
    }
    return NULL;
}

void cmd_syms(char *args) {
    char *filter = skip_spaces(args);
    e68Println("--- rosco_m68k Hardware & Firmware Symbols ---");
    for (size_t i = 0; i < NUM_ROSCO_SYMS; i++) {
        if (*filter != '\0' && !str_contains(rosco_syms[i].name, filter)) {
            continue;
        }
        e68Print("  0x");
        print_hex32(rosco_syms[i].addr);
        e68Print("  ");
        print_str(rosco_syms[i].name);
        size_t len = strlen(rosco_syms[i].name);
        while (len++ < 16) print_char(' ');
        print_str(rosco_syms[i].desc);
        e68Println("");
    }
}

void cmd_regs(char *args) {
    char *p = skip_spaces(args);
    if (*p == '\0') {
        print_all_regs();
        return;
    }

    /* Parse register name token: d0..d7, a0..a7, sp, usp, pc, sr, cacr, vbr */
    char reg_name[8];
    size_t n = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '=' && n < sizeof(reg_name) - 1) {
        char c = *p++;
        if (c >= 'A' && c <= 'Z') c = (char)(c + ('a' - 'A'));
        reg_name[n++] = c;
    }
    reg_name[n] = '\0';
    if (*p == '=') p++;

    uint32_t val = 0;
    if (!parse_hex(&p, &val)) {
        e68Println("Usage: reg [d0-d7|a0-a7|sp|usp|pc|sr|cacr|vbr] <hex_val>");
        return;
    }

    if (reg_name[0] == 'd' && reg_name[1] >= '0' && reg_name[1] <= '7' && reg_name[2] == '\0') {
        g_regs.d[reg_name[1] - '0'] = val;
    } else if (reg_name[0] == 'a' && reg_name[1] >= '0' && reg_name[1] <= '7' && reg_name[2] == '\0') {
        g_regs.a[reg_name[1] - '0'] = val;
    } else if (strcmp(reg_name, "sp") == 0) {
        g_regs.a[7] = val;
    } else if (strcmp(reg_name, "usp") == 0) {
        g_regs.usp = val;
        __asm__ volatile ("movea.l %0, %%a0\n\tmovec %%a0, %%usp" : : "d"(val) : "a0");
    } else if (strcmp(reg_name, "pc") == 0) {
        g_regs.pc = val;
    } else if (strcmp(reg_name, "sr") == 0) {
        g_regs.sr = (uint16_t)val;
    } else if (strcmp(reg_name, "cacr") == 0) {
        g_regs.cacr = val;
        __asm__ volatile ("movec %0, %%cacr" : : "d"(val));
    } else if (strcmp(reg_name, "vbr") == 0) {
        g_regs.vbr = val;
        __asm__ volatile ("movec %0, %%vbr" : : "d"(val));
    } else {
        e68Println("Unknown register.");
        return;
    }

    g_regs.valid = 1;
    e68Print("Updated ");
    e68Print(reg_name);
    e68Print(" = 0x");
    print_hex32(val);
    e68Println("");
}

void cmd_bp(char *args) {
    char *p = skip_spaces(args);
    if (*p == '\0') {
        e68Println("Active Breakpoints (TRAP #12):");
        bool any = false;
        for (int i = 0; i < MAX_BREAKPOINTS; i++) {
            if (bp_table[i].active) {
                e68Print("  #"); print_char('0' + (char)i);
                e68Print(": 0x"); print_hex32(bp_table[i].addr);
                e68Print(" (orig 0x"); print_hex16(bp_table[i].orig_opcode);
                e68Println(")");
                any = true;
            }
        }
        if (!any) e68Println("  (none)");
        return;
    }

    uint32_t addr = 0;
    if (!parse_hex(&p, &addr) || (addr & 1UL) != 0) {
        e68Println("Usage: bp <even_ram_addr>");
        return;
    }

    uint16_t orig = 0;
    if (!safe_read16(addr, &orig)) {
        e68Println("[BUS ERROR] Cannot read target address.");
        return;
    }
    if (!safe_write16(addr, BP_TRAP_OPCODE)) {
        e68Println("[BUS ERROR] Cannot write breakpoint (ROM/read-only?).");
        return;
    }
    uint16_t verify = 0;
    (void)safe_read16(addr, &verify);
    if (verify != BP_TRAP_OPCODE) {
        e68Println("Error: Target address is ROM / read-only (cannot patch TRAP #12).");
        return;
    }

    for (int i = 0; i < MAX_BREAKPOINTS; i++) {
        if (!bp_table[i].active) {
            bp_table[i].addr = addr;
            bp_table[i].orig_opcode = orig;
            bp_table[i].active = true;
            flush_caches();
            e68Print("Breakpoint #"); print_char('0' + (char)i);
            e68Print(" set at 0x"); print_hex32(addr);
            e68Print(" (saved 0x"); print_hex16(orig);
            e68Println(")");
            return;
        }
    }
    (void)safe_write16(addr, orig);
    e68Println("Breakpoint table full (max 8).");
}

void cmd_bpclear(char *args) {
    char *p = skip_spaces(args);
    if (*p == '\0') {
        for (int i = 0; i < MAX_BREAKPOINTS; i++) {
            if (bp_table[i].active) {
                (void)safe_write16(bp_table[i].addr, bp_table[i].orig_opcode);
                bp_table[i].active = false;
            }
        }
        flush_caches();
        e68Println("All breakpoints cleared.");
        return;
    }

    uint32_t addr = 0;
    if (!parse_hex(&p, &addr)) {
        e68Println("Usage: bc [addr]");
        return;
    }
    for (int i = 0; i < MAX_BREAKPOINTS; i++) {
        if (bp_table[i].active && bp_table[i].addr == addr) {
            (void)safe_write16(bp_table[i].addr, bp_table[i].orig_opcode);
            bp_table[i].active = false;
            flush_caches();
            e68Println("Breakpoint cleared.");
            return;
        }
    }
    e68Println("No breakpoint at that address.");
}
