#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "easy68k/easy68k.h"
#include "bus.h"
#include "term.h"
#include "debug.h"
#include "asm.h"

typedef enum {
    EA_DN,    /* Mode 0: Dn */
    EA_AN,    /* Mode 1: An */
    EA_IND,   /* Mode 2: (An) */
    EA_POST,  /* Mode 3: (An)+ */
    EA_PRE,   /* Mode 4: -(An) */
    EA_ABS_L, /* Mode 7, Reg 1: xxx.L */
    EA_IMM    /* Mode 7, Reg 4: #xxx */
} ea_kind_t;

typedef struct {
    ea_kind_t kind;
    uint8_t reg;
    uint32_t val;
} ea_t;

static char to_upper_ch(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static bool str_eq_nocase(const char *a, const char *b) {
    while (*a && *b) {
        if (to_upper_ch(*a++) != to_upper_ch(*b++)) return false;
    }
    return (*a == '\0' && *b == '\0');
}

static bool parse_reg_num(const char *s, char prefix, uint8_t *reg_out) {
    if (to_upper_ch(s[0]) == prefix && s[1] >= '0' && s[1] <= '7' && s[2] == '\0') {
        *reg_out = (uint8_t)(s[1] - '0');
        return true;
    }
    if (prefix == 'A' && str_eq_nocase(s, "SP")) {
        *reg_out = 7;
        return true;
    }
    return false;
}

static bool parse_val_or_sym(const char *tok, uint32_t *out) {
    char buf[48];
    size_t i = 0;
    while (tok[i] && i < sizeof(buf) - 1) {
        buf[i] = tok[i];
        i++;
    }
    buf[i] = '\0';
    char *p = buf;
    return parse_hex(&p, out) && (*skip_spaces(p) == '\0');
}

static bool parse_ea(const char *tok, ea_t *ea) {
    size_t len = strlen(tok);
    if (len == 0) return false;

    uint8_t r = 0;
    if (parse_reg_num(tok, 'D', &r)) {
        ea->kind = EA_DN;
        ea->reg = r;
        ea->val = 0;
        return true;
    }
    if (parse_reg_num(tok, 'A', &r)) {
        ea->kind = EA_AN;
        ea->reg = r;
        ea->val = 0;
        return true;
    }
    if (tok[0] == '#') {
        if (!parse_val_or_sym(tok + 1, &ea->val)) return false;
        ea->kind = EA_IMM;
        ea->reg = 4;
        return true;
    }
    if (len == 4 && tok[0] == '(' && tok[3] == ')') {
        char inner[3] = {tok[1], tok[2], '\0'};
        if (parse_reg_num(inner, 'A', &r)) {
            ea->kind = EA_IND;
            ea->reg = r;
            ea->val = 0;
            return true;
        }
    }
    if (len == 5 && tok[0] == '(' && tok[3] == ')' && tok[4] == '+') {
        char inner[3] = {tok[1], tok[2], '\0'};
        if (parse_reg_num(inner, 'A', &r)) {
            ea->kind = EA_POST;
            ea->reg = r;
            ea->val = 0;
            return true;
        }
    }
    if (len == 5 && tok[0] == '-' && tok[1] == '(' && tok[4] == ')') {
        char inner[3] = {tok[2], tok[3], '\0'};
        if (parse_reg_num(inner, 'A', &r)) {
            ea->kind = EA_PRE;
            ea->reg = r;
            ea->val = 0;
            return true;
        }
    }
    if (parse_val_or_sym(tok, &ea->val)) {
        ea->kind = EA_ABS_L;
        ea->reg = 1;
        return true;
    }
    return false;
}

static uint16_t ea_src_bits(const ea_t *ea) {
    switch (ea->kind) {
    case EA_DN:
        return (uint16_t)(0x00U | ea->reg);
    case EA_AN:
        return (uint16_t)(0x08U | ea->reg);
    case EA_IND:
        return (uint16_t)(0x10U | ea->reg);
    case EA_POST:
        return (uint16_t)(0x18U | ea->reg);
    case EA_PRE:
        return (uint16_t)(0x20U | ea->reg);
    case EA_ABS_L:
        return 0x39U;
    case EA_IMM:
        return 0x3CU;
    }
    return 0;
}

/* Swapped mode/reg field for MOVE destination */
static uint16_t ea_dst_move_bits(const ea_t *ea) {
    uint16_t src = ea_src_bits(ea);
    uint16_t mode = (uint16_t)((src >> 3) & 0x07U);
    uint16_t reg = (uint16_t)(src & 0x07U);
    return (uint16_t)((reg << 9) | (mode << 6));
}

static int append_ea_ext(const ea_t *ea, int size_bytes, uint16_t *words, int n) {
    if (ea->kind == EA_ABS_L) {
        words[n++] = (uint16_t)(ea->val >> 16);
        words[n++] = (uint16_t)(ea->val & 0xFFFFU);
    } else if (ea->kind == EA_IMM) {
        if (size_bytes == 4) {
            words[n++] = (uint16_t)(ea->val >> 16);
            words[n++] = (uint16_t)(ea->val & 0xFFFFU);
        } else {
            words[n++] = (uint16_t)(ea->val & 0xFFFFU);
        }
    }
    return n;
}
// cut
static int encode_line(uint32_t pc, const char *line, uint16_t *out_words) {
    char mnem[16], op1[32], op2[32];
    mnem[0] = op1[0] = op2[0] = '\0';

    const char *p = line;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '\0' || *p == ';' || *p == '*') return 0;

    size_t i = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != ';' && i < sizeof(mnem) - 1) {
        mnem[i++] = to_upper_ch(*p++);
    }
    mnem[i] = '\0';

    while (*p == ' ' || *p == '\t')
        p++;
    i = 0;
    while (*p && *p != ',' && *p != ';' && i < sizeof(op1) - 1) {
        if (*p != ' ' && *p != '\t') op1[i++] = *p;
        p++;
    }
    op1[i] = '\0';

    if (*p == ',') {
        p++;
        i = 0;
        while (*p && *p != ';' && i < sizeof(op2) - 1) {
            if (*p != ' ' && *p != '\t') op2[i++] = *p;
            p++;
        }
        op2[i] = '\0';
    }

    int sz = 2; /* Default .W */
    char *dot = strchr(mnem, '.');
    if (dot) {
        if (dot[1] == 'B')
            sz = 1;
        else if (dot[1] == 'W')
            sz = 2;
        else if (dot[1] == 'L')
            sz = 4;
        else
            return -1;
        *dot = '\0';
    }

    /* Zero-operand instructions */
    if (strcmp(mnem, "NOP") == 0) {
        out_words[0] = 0x4E71U;
        return 1;
    }
    if (strcmp(mnem, "RTS") == 0) {
        out_words[0] = 0x4E75U;
        return 1;
    }
    if (strcmp(mnem, "RTE") == 0) {
        out_words[0] = 0x4E73U;
        return 1;
    }
    if (strcmp(mnem, "RTR") == 0) {
        out_words[0] = 0x4E77U;
        return 1;
    }
    if (strcmp(mnem, "RESET") == 0) {
        out_words[0] = 0x4E70U;
        return 1;
    }
    if (strcmp(mnem, "ILLEGAL") == 0) {
        out_words[0] = 0x4AFCU;
        return 1;
    }

    if (strcmp(mnem, "DC") == 0) {
        uint32_t v = 0;
        if (!parse_val_or_sym(op1, &v)) return -1;
        if (sz == 4) {
            out_words[0] = (uint16_t)(v >> 16);
            out_words[1] = (uint16_t)v;
            return 2;
        }
        out_words[0] = (uint16_t)v;
        return 1;
    }

#if 1
    if (strcmp(mnem, "TRAP") == 0 && op1[0] == '#') {
        uint32_t v = 0;
        const char *num = op1 + 1;
        if (num[0] == '0' && (num[1] == 'x' || num[1] == 'X')) {
            if (!parse_val_or_sym(num, &v) || v > 15) return -1;
        } else {
            while (*num >= '0' && *num <= '9') {
                v = (v * 10U) + (uint32_t)(*num++ - '0');
            }
            if (*num != '\0' || v > 15) return -1;
        }
        out_words[0] = (uint16_t)(0x4E40U | v);
        return 1;
    }
#else
    if (strcmp(mnem, "TRAP") == 0 && op1[0] == '#') {
        uint32_t v = 0;
        if (!parse_val_or_sym(op1 + 1, &v) || v > 15) return -1;
        out_words[0] = (uint16_t)(0x4E40U | v);
        return 1;
    }
#endif
    /* Branches: BRA, BSR, Bcc */
    struct {
        const char *name;
        uint8_t cc;
    } bcc_tab[] = {{"BRA", 0x0}, {"BSR", 0x1}, {"BHI", 0x2}, {"BLS", 0x3}, {"BCC", 0x4}, {"BHS", 0x4},
                   {"BCS", 0x5}, {"BLO", 0x5}, {"BNE", 0x6}, {"BEQ", 0x7}, {"BVC", 0x8}, {"BVS", 0x9},
                   {"BPL", 0xA}, {"BMI", 0xB}, {"BGE", 0xC}, {"BLT", 0xD}, {"BGT", 0xE}, {"BLE", 0xF}};
    for (size_t b = 0; b < sizeof(bcc_tab) / sizeof(bcc_tab[0]); b++) {
        if (strcmp(mnem, bcc_tab[b].name) == 0) {
            uint32_t target = 0;
            if (!parse_val_or_sym(op1, &target) || (target & 1UL)) return -1;
            int32_t disp = (int32_t)target - (int32_t)(pc + 2UL);
            if (disp >= -128 && disp <= 127 && disp != 0) {
                out_words[0] = (uint16_t)(0x6000U | ((uint16_t)bcc_tab[b].cc << 8) | ((uint8_t)disp));
                return 1;
            }
            if (disp >= -32768 && disp <= 32767) {
                out_words[0] = (uint16_t)(0x6000U | ((uint16_t)bcc_tab[b].cc << 8));
                out_words[1] = (uint16_t)(int16_t)disp;
                return 2;
            }
            return -1;
        }
    }

    /* DBRA / DBF Dn, label */
    if (strcmp(mnem, "DBRA") == 0 || strcmp(mnem, "DBF") == 0) {
        ea_t dn;
        uint32_t target = 0;
        if (!parse_ea(op1, &dn) || dn.kind != EA_DN) return -1;
        if (!parse_val_or_sym(op2, &target) || (target & 1UL)) return -1;
        int32_t disp = (int32_t)target - (int32_t)(pc + 2UL);
        if (disp < -32768 || disp > 32767) return -1;
        out_words[0] = (uint16_t)(0x51C8U | dn.reg);
        out_words[1] = (uint16_t)(int16_t)disp;
        return 2;
    }

    ea_t src, dst;
    bool has_src = parse_ea(op1, &src);
    bool has_dst = (op2[0] != '\0') ? parse_ea(op2, &dst) : false;

    /* JMP / JSR */
    if (has_src && !has_dst && (strcmp(mnem, "JMP") == 0 || strcmp(mnem, "JSR") == 0)) {
        if (src.kind != EA_IND && src.kind != EA_ABS_L) return -1;
        uint16_t base = (strcmp(mnem, "JSR") == 0) ? 0x4E80U : 0x4EC0U;
        out_words[0] = (uint16_t)(base | ea_src_bits(&src));
        return append_ea_ext(&src, 4, out_words, 1);
    }

    /* CLR / TST */
    if (has_src && !has_dst && (strcmp(mnem, "CLR") == 0 || strcmp(mnem, "TST") == 0)) {
        if (src.kind == EA_AN || src.kind == EA_IMM) return -1;
        uint16_t sz_bits = (sz == 1) ? 0x0000U : (sz == 2) ? 0x0040U : 0x0080U;
        uint16_t base = (strcmp(mnem, "CLR") == 0) ? 0x4200U : 0x4A00U;
        out_words[0] = (uint16_t)(base | sz_bits | ea_src_bits(&src));
        return append_ea_ext(&src, sz, out_words, 1);
    }

    /* MOVEQ #imm8, Dn */
    if (strcmp(mnem, "MOVEQ") == 0 && has_src && has_dst && src.kind == EA_IMM && dst.kind == EA_DN) {
        out_words[0] = (uint16_t)(0x7000U | ((uint16_t)dst.reg << 9) | (uint8_t)src.val);
        return 1;
    }

    /* LEA <abs.L>, An */
    if (strcmp(mnem, "LEA") == 0 && has_src && has_dst && src.kind == EA_ABS_L && dst.kind == EA_AN) {
        out_words[0] = (uint16_t)(0x41F9U | ((uint16_t)dst.reg << 9));
        return append_ea_ext(&src, 4, out_words, 1);
    }

    /* MOVE / MOVEA */
    if ((strcmp(mnem, "MOVE") == 0 || strcmp(mnem, "MOVEA") == 0) && has_src && has_dst) {
        if (dst.kind == EA_IMM) return -1;
        uint16_t sz_bits = (sz == 1) ? 0x1000U : (sz == 2) ? 0x3000U : 0x2000U;
        out_words[0] = (uint16_t)(sz_bits | ea_dst_move_bits(&dst) | ea_src_bits(&src));
        int n = append_ea_ext(&src, sz, out_words, 1);
        return append_ea_ext(&dst, sz, out_words, n);
    }

    /* ADDQ / SUBQ #1..8, <ea> */
    if ((strcmp(mnem, "ADDQ") == 0 || strcmp(mnem, "SUBQ") == 0) && has_src && has_dst && src.kind == EA_IMM) {
        if (src.val < 1 || src.val > 8 || dst.kind == EA_IMM) return -1;
        uint16_t q = (uint16_t)(src.val & 0x07U);
        uint16_t sz_bits = (sz == 1) ? 0x0000U : (sz == 2) ? 0x0040U : 0x0080U;
        uint16_t base = (strcmp(mnem, "ADDQ") == 0) ? 0x5000U : 0x5100U;
        out_words[0] = (uint16_t)(base | (q << 9) | sz_bits | ea_src_bits(&dst));
        return append_ea_ext(&dst, sz, out_words, 1);
    }

    /* ADD / SUB / CMP / AND / OR / EOR */
    if (has_src && has_dst && dst.kind == EA_DN) {
        uint16_t sz_bits = (sz == 1) ? 0x0000U : (sz == 2) ? 0x0040U : 0x0080U;
        uint16_t op_base = 0;
        bool valid_op = true;
        if (strcmp(mnem, "ADD") == 0)
            op_base = 0xD000U;
        else if (strcmp(mnem, "SUB") == 0)
            op_base = 0x9000U;
        else if (strcmp(mnem, "CMP") == 0)
            op_base = 0xB000U;
        else if (strcmp(mnem, "AND") == 0)
            op_base = 0xC000U;
        else if (strcmp(mnem, "OR") == 0)
            op_base = 0x8000U;
        else
            valid_op = false;

        if (valid_op) {
            out_words[0] = (uint16_t)(op_base | ((uint16_t)dst.reg << 9) | sz_bits | ea_src_bits(&src));
            return append_ea_ext(&src, sz, out_words, 1);
        }
    }

    return -1;
}

void cmd_asm(char *args, uint32_t *last_addr) {
    uint32_t pc = *last_addr;
    char *p = skip_spaces(args);
    if (*p != '\0' && !parse_hex(&p, &pc)) {
        e68Println("Usage: asm [even_ram_addr]");
        return;
    }
    if ((pc & 1UL) != 0) {
        e68Println("Error: Assembly address must be even.");
        return;
    }

    e68Println("Interactive 68000/68030 Assembler (blank line or '.' to exit):");
    char line_buf[80];
    uint16_t words[6];

    while (true) {
        e68Print("0x");
        print_hex32(pc);
        e68Print(" > ");
        //        e68ReadlnStr(line_buf);
        mon_readline(line_buf, sizeof(line_buf));

        char *trimmed = skip_spaces(line_buf);
        if (*trimmed == '\0' || strcmp(trimmed, ".") == 0) {
            break;
        }

        int count = encode_line(pc, trimmed, words);
        if (count < 0) {
            e68Println("  Syntax / unsupported operand error.");
            continue;
        }
        if (count == 0) continue;

        bool ok = true;
        for (int w = 0; w < count; w++) {
            uint32_t addr = pc + ((uint32_t)w * 2UL);
            uint16_t rb = 0;
            if (!safe_write16(addr, words[w]) || !safe_read16(addr, &rb) || rb != words[w]) {
                e68Println("  [BUS ERROR / ROM] Write failed.");
                ok = false;
                break;
            }
        }
        if (!ok) break;

        e68Print("  ");
        for (int w = 0; w < count; w++) {
            print_hex16(words[w]);
            print_char(' ');
        }
        e68Println("");
        pc += ((uint32_t)count * 2UL);
    }

    flush_caches();
    *last_addr = pc;
}
