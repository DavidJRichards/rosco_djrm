#include "xedit_core.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>

static char ed_buf[XEDIT_MAX_BYTES];
static uint8_t ed_raw[XEDIT_MAX_BYTES];

static void ed_memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return;
    if (d < s) {
        for (size_t i = 0; i < n; i++)
            d[i] = s[i];
    } else {
        for (size_t i = n; i > 0; i--)
            d[i - 1] = s[i - 1];
    }
}

static uint8_t ed_read_key(void) {
    uint8_t ch = (uint8_t)mcInputchar();
    if (ch != 0x1B) return ch;
    for (int w = 0; w < 20 && !mcCheckInput(); w++)
        mcBusywait(500);
    if (!mcCheckInput()) return 0x1B;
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
                if (mcCheckInput()) (void)mcInputchar();
                if (b2 == '1') return 0x85; /* Home */
                if (b2 == '3') return 0x87; /* Delete */
                if (b2 == '4') return 0x86; /* End */
                if (b2 == '5') return 0x88; /* PgUp */
                if (b2 == '6') return 0x89; /* PgDn */
            }
        }
    }
    return 0;
}

typedef enum { EOL_LF = 0, EOL_CRLF = 1, EOL_CR = 2 } eol_style_t;

static bool ed_save_file(const char *path, size_t len, eol_style_t eol) {
    FILE *f = fl_fopen(path, "wb");
    if (!f && path[0] == '/') f = fl_fopen(path + 1, "wb");
    if (!f) return false;

    size_t out_len = 0;
    for (size_t i = 0; i < len && out_len < sizeof(ed_raw) - 2U; i++) {
        if (ed_buf[i] == '\n') {
            if (eol == EOL_CRLF) {
                ed_raw[out_len++] = '\r';
                ed_raw[out_len++] = '\n';
            } else if (eol == EOL_CR) {
                ed_raw[out_len++] = '\r';
            } else {
                ed_raw[out_len++] = '\n';
            }
        } else {
            ed_raw[out_len++] = (uint8_t)ed_buf[i];
        }
    }

    bool ok = true;
    if (out_len > 0) {
        ok = (fl_fwrite(ed_raw, 1, (int)out_len, f) == (int)out_len);
    }
    fl_fclose(f);
    return ok;
}

static size_t ed_line_start(size_t pos) {
    while (pos > 0 && ed_buf[pos - 1] != '\n')
        pos--;
    return pos;
}

static size_t ed_line_end(size_t pos, size_t len) {
    while (pos < len && ed_buf[pos] != '\n')
        pos++;
    return pos;
}

bool xedit_text_file(const char *path, int cols, int rows) {
    if (cols < 40) cols = 80;
    if (rows < 12) rows = 30;

    size_t raw_len = 0;
    FILE *f = fl_fopen(path, "rb");
    if (!f && path[0] == '/') f = fl_fopen(path + 1, "rb");
    if (f) {
        int n = fl_fread(ed_raw, 1, sizeof(ed_raw) - 2U, f);
        if (n > 0) raw_len = (size_t)n;
        fl_fclose(f);
    }

    /* Normalize CRLF (\r\n), CR (\r), and LF (\n) into internal '\n' */
    size_t len = 0;
    bool saw_crlf = false;
    bool saw_cr = false;
    bool saw_lf = false;

    for (size_t i = 0; i < raw_len && len < XEDIT_MAX_BYTES - 2U; i++) {
        uint8_t c = ed_raw[i];
        if (c == '\r') {
            if (i + 1U < raw_len && ed_raw[i + 1U] == '\n') {
                saw_crlf = true;
                i++;
            } else {
                saw_cr = true;
            }
            ed_buf[len++] = '\n';
        } else if (c == '\n') {
            saw_lf = true;
            ed_buf[len++] = '\n';
        } else if (c == '\t' || (c >= 32U && c < 127U)) {
            ed_buf[len++] = (char)c;
        } else {
            ed_buf[len++] = ' ';
        }
    }
    ed_buf[len] = '\0';

    eol_style_t eol = saw_crlf ? EOL_CRLF : (saw_cr && !saw_lf ? EOL_CR : EOL_LF);

    size_t cursor = 0;
    int top_line = 0;
    int left_col = 0;
    bool modified = false;
    bool saved_any = false;
    int text_rows = rows - 4;
    int text_cols = cols - 2;

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");

    while (true) {
        int total_lines = 1;
        int cur_line = 0;
        int cur_col = 0;
        for (size_t i = 0; i < len; i++) {
            if (i == cursor) cur_line = total_lines - 1;
            if (ed_buf[i] == '\n') {
                if (i < cursor) cur_col = 0;
                total_lines++;
            } else if (i < cursor) {
                cur_col++;
            }
        }
        if (cursor == len) cur_line = total_lines - 1;

        if (cur_line < top_line) top_line = cur_line;
        if (cur_line >= top_line + text_rows) top_line = cur_line - text_rows + 1;

        if (cur_col < left_col) left_col = cur_col;
        if (cur_col >= left_col + text_cols) left_col = cur_col - text_cols + 1;

        char hdr[160];
        snprintf(hdr, sizeof(hdr),
                 "\x1b[1;1H\x1b[0;30;46m XEDIT (%s)  \x1b[1;33;46mCtrl+S\x1b[0;30;46m:Save  "
                 "\x1b[1;33;46mEsc\x1b[0;30;46m:Exit  Arrows/Home/End/PgUp/PgDn/BS/Del%*s\x1b[0m",
                 path, cols > 76 ? cols - 76 : 0, "");
        mcPrint(hdr);

        size_t pos = 0;
        int line_idx = 0;
        while (line_idx < top_line && pos < len) {
            if (ed_buf[pos++] == '\n') line_idx++;
        }

        for (int r = 0; r < text_rows; r++) {
            snprintf(hdr, sizeof(hdr), "\x1b[%d;1H\x1b[0;37;40m ", r + 3);
            mcPrint(hdr);
            int src_col = 0;
            int vis_c = 0;
            while (pos < len && ed_buf[pos] != '\n') {
                char ch = ed_buf[pos];
                if (ch == '\t') ch = ' ';
                if (src_col >= left_col && vis_c < text_cols) {
                    if (pos == cursor) {
                        snprintf(hdr, sizeof(hdr), "\x1b[0;30;42m%c\x1b[0;37;40m", ch);
                        mcPrint(hdr);
                    } else {
                        mcPrintchar(ch);
                    }
                    vis_c++;
                }
                src_col++;
                pos++;
            }
            if (pos == cursor && src_col >= left_col && vis_c < text_cols) {
                mcPrint("\x1b[0;30;42m \x1b[0;37;40m");
                vis_c++;
            }
            while (vis_c++ < text_cols)
                mcPrintchar(' ');
            if (pos < len && ed_buf[pos] == '\n') pos++;
        }

        const char *eol_tag = (eol == EOL_CRLF) ? "CRLF" : (eol == EOL_CR ? "CR  " : "LF  ");
        snprintf(hdr, sizeof(hdr), "\x1b[%d;1H\x1b[0;30;46m Line:%d/%d  Col:%d  %s  Bytes:%lu/%d  %s%*s\x1b[0m", rows,
                 cur_line + 1, total_lines, cur_col + 1, eol_tag, (unsigned long)len, XEDIT_MAX_BYTES - 2,
                 modified ? "MODIFIED" : "Saved   ", cols > 64 ? cols - 64 : 0, "");
        mcPrint(hdr);

        uint8_t k = ed_read_key();
        if (k == 0x1B) { /* Esc */
            if (modified) {
                snprintf(hdr, sizeof(hdr), "\x1b[%d;2H\x1b[1;33;40mSave changes before exit? (Y/N): \x1b[0m", rows - 1);
                mcPrint(hdr);
                char ans = (char)mcInputchar();
                if (ans == 'y' || ans == 'Y') {
                    if (ed_save_file(path, len, eol)) saved_any = true;
                }
            }
            break;
        } else if (k == 0x13) { /* Ctrl+S */
            if (ed_save_file(path, len, eol)) {
                modified = false;
                saved_any = true;
            }
        } else if (k == 0x84) { /* Left */
            if (cursor > 0) cursor--;
        } else if (k == 0x83) { /* Right */
            if (cursor < len) cursor++;
        } else if (k == 0x85) { /* Home */
            cursor = ed_line_start(cursor);
        } else if (k == 0x86) { /* End */
            cursor = ed_line_end(cursor, len);
        } else if (k == 0x81) { /* Up */
            size_t ls = ed_line_start(cursor);
            if (ls > 0) {
                size_t col = cursor - ls;
                size_t prev_end = ls - 1;
                size_t prev_start = ed_line_start(prev_end);
                size_t prev_len = prev_end - prev_start;
                cursor = prev_start + (col < prev_len ? col : prev_len);
            }
        } else if (k == 0x82) { /* Down */
            size_t ls = ed_line_start(cursor);
            size_t le = ed_line_end(cursor, len);
            if (le < len) {
                size_t col = cursor - ls;
                size_t next_start = le + 1;
                size_t next_end = ed_line_end(next_start, len);
                size_t next_len = next_end - next_start;
                cursor = next_start + (col < next_len ? col : next_len);
            }
        } else if (k == 0x88 || k == 0x89) { /* PgUp / PgDn */
            int step = text_rows > 2 ? text_rows - 2 : 10;
            for (int s = 0; s < step; s++) {
                if (k == 0x88) {
                    size_t ls = ed_line_start(cursor);
                    if (ls == 0) break;
                    cursor = ed_line_start(ls - 1);
                } else {
                    size_t le = ed_line_end(cursor, len);
                    if (le >= len) break;
                    cursor = le + 1;
                }
            }
        } else if (k == 0x08 || k == 0x7F) { /* Backspace / Rubout */
            if (cursor > 0) {
                ed_memmove(&ed_buf[cursor - 1], &ed_buf[cursor], len - cursor + 1);
                cursor--;
                len--;
                modified = true;
            }
        } else if (k == 0x87) { /* Forward Delete */
            if (cursor < len) {
                ed_memmove(&ed_buf[cursor], &ed_buf[cursor + 1], len - cursor);
                len--;
                modified = true;
            }
        } else if (k == '\r' || k == '\n') {
            if (len + 1 < XEDIT_MAX_BYTES - 2) {
                ed_memmove(&ed_buf[cursor + 1], &ed_buf[cursor], len - cursor + 1);
                ed_buf[cursor++] = '\n';
                len++;
                modified = true;
            }
        } else if ((k >= 32 && k < 127) || k == '\t') {
            if (len + 1 < XEDIT_MAX_BYTES - 2) {
                ed_memmove(&ed_buf[cursor + 1], &ed_buf[cursor], len - cursor + 1);
                ed_buf[cursor++] = (char)k;
                len++;
                modified = true;
            }
        }
    }

    mcPrint("\x1b[0;37;40m\x1b[2J\x1b[H");
    return saved_any;
}
