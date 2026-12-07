#include <stddef.h>
#include "term.h"
#include "easy68k/easy68k.h"
#include "debug.h"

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

#if 1
bool parse_hex(char **str, uint32_t *out) {
    char *p = skip_spaces(*str);
    uint32_t base = 16;
	
	/* Inside parse_hex(), right after char *p = skip_spaces(*str); */
	char sym_buf[24];
	size_t s = 0;
	char *scan = p;
	while (*scan && *scan != ' ' && *scan != '\t' && *scan != '\r' && *scan != '\n' && s < sizeof(sym_buf) - 1) {
		sym_buf[s++] = *scan++;
	}
	sym_buf[s] = '\0';
	if (s > 0 && lookup_rosco_symbol(sym_buf, out)) {
		*str = scan;
		return true;
	}
	
    if (*p == '0' && (*(p + 1) == 'x' || *(p + 1) == 'X')) {
        p += 2;
    } else if (*p == '$') {
        p += 1;
    } else if (*p == '0' && (*(p + 1) == 'd' || *(p + 1) == 'D')) {
        base = 10;
        p += 2;
    } else if (*p == '#') {
        base = 10;
        p += 1;
    }

    uint32_t val = 0;
    bool found = false;

    while (*p) {
        char c = *p;
        uint32_t digit = 16;

        if (c >= '0' && c <= '9') {
            digit = (uint32_t)(c - '0');
        } else if (base == 16 && c >= 'a' && c <= 'f') {
            digit = (uint32_t)(c - 'a' + 10);
        } else if (base == 16 && c >= 'A' && c <= 'F') {
            digit = (uint32_t)(c - 'A' + 10);
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            break;
        } else {
            return false;
        }

        if (digit >= base) {
            return false;
        }

        val = (val * base) + digit;
        found = true;
        p++;
    }

    if (found) {
        *out = val;
        *str = p;
    }
    return found;
}
#else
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
#endif