#include <stddef.h>
#include <string.h>
#include <machine.h>
#include "term.h"
#include "easy68k/easy68k.h"
#include "debug.h"

static void term_memmove(char *dst, const char *src, size_t n) {
    if (dst < src) {
        for (size_t i = 0; i < n; i++)
            dst[i] = src[i];
    } else if (dst > src) {
        for (size_t i = n; i > 0; i--)
            dst[i - 1] = src[i - 1];
    }
}

void print_char(char c) {
    char s[2] = {c, '\0'};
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

#define HIST_SIZE 8
#define HIST_MAX_LEN 96

static char hist_buf[HIST_SIZE][HIST_MAX_LEN];
static int hist_count = 0;

static void term_out_str(const char *s) {
    while (*s) {
        mcPrintchar(*s++);
    }
}

static void term_redraw_tail(const char *buf, size_t len, size_t pos) {
    /* Print characters from cursor to end, clear trailing char, then move cursor back */
    for (size_t i = pos; i < len; i++) {
        mcPrintchar(buf[i]);
    }
    mcPrintchar(' ');
    size_t back = (len - pos) + 1;
    for (size_t i = 0; i < back; i++) {
        mcPrintchar('\b');
    }
}

static void term_replace_line(char *buf, size_t max_len, size_t *len, size_t *pos, const char *replacement) {
    /* Move cursor to column 0 of input, overwrite with spaces, then print replacement */
    while (*pos > 0) {
        mcPrintchar('\b');
        (*pos)--;
    }
    for (size_t i = 0; i < *len; i++) {
        mcPrintchar(' ');
    }
    for (size_t i = 0; i < *len; i++) {
        mcPrintchar('\b');
    }

    size_t new_len = strlen(replacement);
    if (new_len >= max_len) new_len = max_len - 1;
    memcpy(buf, replacement, new_len);
    buf[new_len] = '\0';

    term_out_str(buf);
    *len = new_len;
    *pos = new_len;
}

static void hist_push(const char *line) {
    if (line[0] == '\0') return;
    /* Avoid duplicate consecutive entries */
    if (hist_count > 0 && strcmp(hist_buf[0], line) == 0) return;

    int limit = (hist_count < HIST_SIZE) ? hist_count : (HIST_SIZE - 1);
    for (int i = limit; i > 0; i--) {
        memcpy(hist_buf[i], hist_buf[i - 1], HIST_MAX_LEN);
    }
    size_t n = strlen(line);
    if (n >= HIST_MAX_LEN) n = HIST_MAX_LEN - 1;
    memcpy(hist_buf[0], line, n);
    hist_buf[0][n] = '\0';
    if (hist_count < HIST_SIZE) hist_count++;
}

size_t mon_readline(char *buf, size_t max_len) {
    if (max_len == 0) return 0;
    size_t len = 0;
    size_t pos = 0;
    int hist_idx = -1;
    char saved_current[HIST_MAX_LEN];
    saved_current[0] = '\0';
    buf[0] = '\0';

    while (true) {
        int ch = mcReadchar();

        /* Enter (CR or LF) */
        if (ch == '\r' || ch == '\n') {
            mcPrintchar('\r');
            mcPrintchar('\n');
            buf[len] = '\0';
            hist_push(buf);
            return len;
        }
        /* ... rest of mon_readline unchanged ... */

        /* ANSI / VT100 Escape Sequences: ESC [ A/B/C/D/H/F/3~ */
        if (ch == 0x1B) {
            int c1 = mcReadchar();
            if (c1 == '[' || c1 == 'O') {
                int c2 = mcReadchar();
                if (c2 == 'A') { /* Up Arrow: older history */
                    if (hist_idx + 1 < hist_count) {
                        if (hist_idx == -1) {
                            size_t n = (len < HIST_MAX_LEN - 1) ? len : (HIST_MAX_LEN - 1);
                            memcpy(saved_current, buf, n);
                            saved_current[n] = '\0';
                        }
                        hist_idx++;
                        term_replace_line(buf, max_len, &len, &pos, hist_buf[hist_idx]);
                    }
                } else if (c2 == 'B') { /* Down Arrow: newer history */
                    if (hist_idx >= 0) {
                        hist_idx--;
                        const char *src = (hist_idx >= 0) ? hist_buf[hist_idx] : saved_current;
                        term_replace_line(buf, max_len, &len, &pos, src);
                    }
                } else if (c2 == 'C') { /* Right Arrow */
                    if (pos < len) {
                        mcPrintchar(buf[pos]);
                        pos++;
                    }
                } else if (c2 == 'D') { /* Left Arrow */
                    if (pos > 0) {
                        mcPrintchar('\b');
                        pos--;
                    }
                } else if (c2 == 'H') { /* Home */
                    while (pos > 0) {
                        mcPrintchar('\b');
                        pos--;
                    }
                } else if (c2 == 'F') { /* End */
                    while (pos < len) {
                        mcPrintchar(buf[pos]);
                        pos++;
                    }
                } else if (c2 >= '1' && c2 <= '9') {
                    int c3 = mcReadchar();                     /* Consume '~' */
                    if (c2 == '3' && c3 == '~' && pos < len) { /* Forward Delete */
                        term_memmove(&buf[pos], &buf[pos + 1], len - pos);
                        len--;
                        term_redraw_tail(buf, len, pos);
                    } else if ((c2 == '1' || c2 == '7') && c3 == '~') {
                        while (pos > 0) {
                            mcPrintchar('\b');
                            pos--;
                        }
                    } else if ((c2 == '4' || c2 == '8') && c3 == '~') {
                        while (pos < len) {
                            mcPrintchar(buf[pos]);
                            pos++;
                        }
                    }
                }
            }
            continue;
        }

        /* Ctrl+A (Home) */
        if (ch == 0x01) {
            while (pos > 0) {
                mcPrintchar('\b');
                pos--;
            }
            continue;
        }

        /* Ctrl+E (End) */
        if (ch == 0x05) {
            while (pos < len) {
                mcPrintchar(buf[pos]);
                pos++;
            }
            continue;
        }

        /* Ctrl+U (Clear entire line) */
        if (ch == 0x15) {
            term_replace_line(buf, max_len, &len, &pos, "");
            continue;
        }

        /* Backspace (0x08) or DEL (0x7F) */
        if (ch == 0x08 || ch == 0x7F) {
            if (pos > 0) {
                term_memmove(&buf[pos - 1], &buf[pos], len - pos + 1);
                pos--;
                len--;
                mcPrintchar('\b');
                term_redraw_tail(buf, len, pos);
            }
            continue;
        }

        /* Printable ASCII characters */
        if (ch >= 0x20 && ch <= 0x7E) {
            if (len + 1 < max_len) {
                term_memmove(&buf[pos + 1], &buf[pos], len - pos + 1);
                buf[pos] = (char)ch;
                len++;
                mcPrintchar((char)ch);
                pos++;
                if (pos < len) {
                    term_redraw_tail(buf, len, pos);
                }
            }
        }
    }
}