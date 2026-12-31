#include "xtui_edit.h"
#include "xtui.h"
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>

#define EDIT_MAX_LINES 512

static uint8_t edit_buf[XTUI_EDIT_MAX_BYTES];
static uint8_t io_buf[XTUI_EDIT_MAX_BYTES];
static uint32_t line_starts[EDIT_MAX_LINES];

static FILE *open_edit_file(const char *full_path, const char *mode) {
    FILE *f = fl_fopen(full_path, mode);
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, mode);
    }
    return f;
}

static void edit_memmove(void *dst, const void *src, size_t n) {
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

bool xtui_edit_file(const char *full_path, uint32_t file_size, uint32_t cluster, xtui_cluster_read_fn fallback_read) {
    if (file_size >= XTUI_EDIT_MAX_BYTES - 2U) {
        xtui_message_box("Edit File", "File too large for 16KB editor:", full_path);
        return false;
    }

    uint32_t raw_len = 0;
    bool use_crlf = false;
    bool any_saved = false;

    memset(edit_buf, 0, sizeof(edit_buf));
    xtui_clear(XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK));

    FILE *f = open_edit_file(full_path, "rb");
    if (f) {
        int n = fl_fread(io_buf, 1, XTUI_EDIT_MAX_BYTES - 2U, f);
        raw_len = (n > 0) ? (uint32_t)n : 0U;
        fl_fclose(f);
    } else if (file_size > 0 && fallback_read) {
        raw_len = fallback_read(cluster, file_size, io_buf, XTUI_EDIT_MAX_BYTES - 2U);
    }

    uint32_t len = 0;
    for (uint32_t i = 0; i < raw_len && len < XTUI_EDIT_MAX_BYTES - 2U; i++) {
        uint8_t c = io_buf[i];
        if (c == '\r') {
            if (i + 1U < raw_len && io_buf[i + 1U] == '\n') {
                use_crlf = true;
                i++;
            }
            edit_buf[len++] = '\n';
        } else if (c == '\n' || c == '\t' || (c >= 32U && c < 127U)) {
            edit_buf[len++] = c;
        } else {
            edit_buf[len++] = ' ';
        }
    }

    uint8_t cols = xtui_cols();
    uint8_t rows = xtui_rows();
    int vis_h = (int)rows - 4;
    int vis_w = (int)cols - 2;
    if (vis_h < 4) vis_h = 4;
    if (vis_w < 10) vis_w = 10;

    uint32_t cur = 0;
    int top_line = 0;
    int left_col = 0;
    bool modified = false;

    uint8_t bar_top = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t bar_bot = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t key_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN);
    uint8_t box_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK);
    uint8_t txt_attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
    uint8_t cur_attr = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_GREEN);

    while (true) {
        int cur_line = 0, cur_col = 0, total_lines = 1;
        line_starts[0] = 0;

        for (uint32_t i = 0; i < len; i++) {
            if (i == cur) {
                cur_line = total_lines - 1;
                cur_col = (int)(i - line_starts[cur_line]);
            }
            if (edit_buf[i] == '\n') {
                if (total_lines < EDIT_MAX_LINES) {
                    line_starts[total_lines] = i + 1U;
                }
                total_lines++;
            }
        }
        if (cur == len) {
            cur_line = total_lines - 1;
            if (cur_line >= EDIT_MAX_LINES) cur_line = EDIT_MAX_LINES - 1;
            cur_col = (int)(len - line_starts[cur_line]);
        }

        if (cur_line < top_line) top_line = cur_line;
        if (cur_line >= top_line + vis_h) top_line = cur_line - vis_h + 1;
        if (top_line < 0) top_line = 0;

        if (cur_col < left_col) left_col = cur_col;
        if (cur_col >= left_col + vis_w) left_col = cur_col - vis_w + 1;
        if (left_col < 0) left_col = 0;

        xtui_fill_rect(0, 0, cols, 1, ' ', bar_top);
        xtui_fill_rect(0, 0, cols, 1, ' ', bar_top);
        xtui_puts(1, 0, "XTUI EDITOR   ", bar_top);
        xtui_puts(15, 0, "Ctrl+S", key_attr);
        xtui_puts(21, 0, " Save   ", bar_top);
        xtui_puts(29, 0, "Esc", key_attr);
        xtui_puts(32, 0, " Exit   ", bar_top);
        xtui_puts(40, 0, "Arrows/Home/End/PgUp/PgDn", key_attr);
        xtui_puts(65, 0, " Move", bar_top);

        xtui_draw_box(0, 1, cols, rows - 2, true, full_path, box_attr);

        for (int r = 0; r < vis_h; r++) {
            int lidx = top_line + r;
            int sy = 2 + r;
            xtui_fill_rect(1, sy, vis_w, 1, ' ', txt_attr);
            if (lidx < total_lines && lidx < EDIT_MAX_LINES) {
                uint32_t p = line_starts[lidx];
                int col = 0;
                while (p < len && edit_buf[p] != '\n') {
                    if (col >= left_col && col < left_col + vis_w) {
                        char ch = (edit_buf[p] == '\t') ? ' ' : (char)edit_buf[p];
                        xtui_putc(1 + (col - left_col), sy, ch, txt_attr);
                    }
                    col++;
                    p++;
                }
            }
        }

        int scr_cx = 1 + (cur_col - left_col);
        int scr_cy = 2 + (cur_line - top_line);
        char under = (cur < len && edit_buf[cur] != '\n' && edit_buf[cur] != '\t') ? (char)edit_buf[cur] : ' ';
        xtui_putc(scr_cx, scr_cy, under, cur_attr);

        xtui_fill_rect(0, rows - 1, cols, 1, ' ', bar_bot);
        char st[112];
        int slen = snprintf(st, sizeof(st), "Line:%d/%d  Col:%d  Bytes:%lu/%d  ", cur_line + 1, total_lines,
                            cur_col + 1, (unsigned long)len, XTUI_EDIT_MAX_BYTES - 2);
        xtui_puts_clipped(1, rows - 1, cols - 2, st, bar_bot);
        if (slen > 0 && 1 + slen < cols - 10) {
            xtui_puts(1 + slen, rows - 1, modified ? "MODIFIED" : "Saved",
                      modified ? XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN) : bar_bot);
        }
        xtui_refresh();

        xtui_event_t ev;
        while (!xtui_poll_event(&ev)) {
            mcBusywait(2000);
        }
        if (ev.type == EV_MOUSE_MOVE) {
            xtui_refresh();
            continue;
        }

        bool want_save = false;
        bool want_exit = false;

        if (ev.type == EV_KEY_ESC) {
            if (modified) {
                want_save = xtui_confirm_box("Unsaved Changes", "Save changes before closing?", full_path);
            }
            want_exit = true;
        } else if (ev.type == EV_KEY_CHAR && (uint8_t)ev.ch == 0x13U) {
            want_save = true;
        } else if (ev.type == EV_KEY_LEFT) {
            if (cur > 0) cur--;
        } else if (ev.type == EV_KEY_RIGHT) {
            if (cur < len) cur++;
        } else if (ev.type == EV_KEY_HOME) {
            cur = line_starts[cur_line];
        } else if (ev.type == EV_KEY_END) {
            uint32_t p = line_starts[cur_line];
            while (p < len && edit_buf[p] != '\n')
                p++;
            cur = p;
        } else if (ev.type == EV_KEY_UP || ev.type == EV_KEY_PGUP) {
            int step = (ev.type == EV_KEY_PGUP) ? vis_h : 1;
            int target_line = cur_line - step;
            if (target_line < 0) target_line = 0;
            uint32_t p = line_starts[target_line];
            int c = 0;
            while (p < len && edit_buf[p] != '\n' && c < cur_col) {
                p++;
                c++;
            }
            cur = p;
        } else if (ev.type == EV_KEY_DOWN || ev.type == EV_KEY_PGDN) {
            int step = (ev.type == EV_KEY_PGDN) ? vis_h : 1;
            int target_line = cur_line + step;
            if (target_line >= total_lines) target_line = total_lines - 1;
            if (target_line >= EDIT_MAX_LINES) target_line = EDIT_MAX_LINES - 1;
            uint32_t p = line_starts[target_line];
            int c = 0;
            while (p < len && edit_buf[p] != '\n' && c < cur_col) {
                p++;
                c++;
            }
            cur = p;
        } else if (ev.type == EV_KEY_ENTER) {
            if (len + 1U < XTUI_EDIT_MAX_BYTES - 2U) {
                edit_memmove(edit_buf + cur + 1U, edit_buf + cur, len - cur);
                edit_buf[cur++] = '\n';
                len++;
                modified = true;
            }
        } else if (ev.type == EV_KEY_TAB) {
            if (len + 4U < XTUI_EDIT_MAX_BYTES - 2U) {
                edit_memmove(edit_buf + cur + 4U, edit_buf + cur, len - cur);
                memset(edit_buf + cur, ' ', 4);
                cur += 4U;
                len += 4U;
                modified = true;
            }
        } else if (ev.type == EV_KEY_CHAR) {
            uint8_t ch = (uint8_t)ev.ch;
            if (ch == 0x08U || ch == 0x7FU) {
                if (cur > 0) {
                    edit_memmove(edit_buf + cur - 1U, edit_buf + cur, len - cur);
                    cur--;
                    len--;
                    modified = true;
                }
            } else if (ch >= 32U && ch < 127U && len + 1U < XTUI_EDIT_MAX_BYTES - 2U) {
                edit_memmove(edit_buf + cur + 1U, edit_buf + cur, len - cur);
                edit_buf[cur++] = ch;
                len++;
                modified = true;
            }
        }

        if (want_save) {
            uint32_t out_len = 0;
            for (uint32_t i = 0; i < len && out_len < sizeof(io_buf) - 2U; i++) {
                if (edit_buf[i] == '\n' && use_crlf) {
                    io_buf[out_len++] = '\r';
                }
                io_buf[out_len++] = edit_buf[i];
            }
            FILE *fout = open_edit_file(full_path, "wb");
            if (fout) {
                int w = fl_fwrite(io_buf, 1, out_len, fout);
                fl_fclose(fout);
                if (w == (int)out_len) {
                    modified = false;
                    any_saved = true;
                } else {
                    xtui_message_box("Save Error", "Short write saving file:", full_path);
                }
            } else {
                xtui_message_box("Save Error", "Cannot open file for write:", full_path);
            }
        }

        if (want_exit) {
            break;
        }
    }

    return any_saved;
}
