#include "term.h"
#include "easy68k/easy68k.h"

void print_char(char c) {
    char s[2] = { c, '\0' };
    e68Print(s);
}

static void print_hex_digit(uint8_t nibble) {
    nibble &= 0x0F;
    print_char(nibble < 10 ? ('0' + nibble) : ('A' + (nibble - 10)));
}

void print_hex8(uint8_t val) {
    print_hex_digit(val >> 4);
    print_hex_digit(val);
}

void print_hex16(uint16_t val) {
    print_hex8((uint8_t)(val >> 8));
    print_hex8((uint8_t)val);
}

void print_hex32(uint32_t val) {
    print_hex16((uint16_t)(val >> 16));
    print_hex16((uint16_t)val);
}

char *skip_spaces(char *p) {
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

bool parse_hex(char **str, uint32_t *out) {
    char *p = skip_spaces(*str);
    uint32_t val = 0;
    bool found = false;

    while (*p) {
        char c = *p;
        if (c >= '0' && c <= '9') {
            val = (val << 4) | (uint32_t)(c - '0');
            found = true;
        } else if (c >= 'a' && c <= 'f') {
            val = (val << 4) | (uint32_t)(c - 'a' + 10);
            found = true;
        } else if (c >= 'A' && c <= 'F') {
            val = (val << 4) | (uint32_t)(c - 'A' + 10);
            found = true;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            break;
        } else {
            return false;
        }
        p++;
    }

    if (found) {
        *out = val;
        *str = p;
    }
    return found;
}
