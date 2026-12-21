#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xtui.h"

#define MAX_FILES     256
#define VIEW_BUF_SIZE 16384
#define MAX_VIEW_ROWS 512

typedef struct {
    char     name[96];
    uint32_t size;
    uint32_t cluster;
    bool     is_dir;
} dir_entry_t;

static dir_entry_t files[MAX_FILES];
static int         file_count = 0;
static char        cur_dir[64] = "/";

static uint8_t     view_buf[VIEW_BUF_SIZE];
static uint32_t    view_len = 0;
static char        view_lines[MAX_VIEW_ROWS][64];
static int         view_row_count = 0;
static bool        hex_mode = false;
static char        active_file[64] = "(None)";

static uint8_t cur_drive = 0; /* 0 = primary SD, 1 = secondary SD (if supported) */

static bool is_bin_file(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    return ((dot[1] == 'b' || dot[1] == 'B') &&
            (dot[2] == 'i' || dot[2] == 'I') &&
            (dot[3] == 'n' || dot[3] == 'N') &&
            dot[4] == '\0');
}

static uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

static uint8_t exec_stage[131072]; /* 128 KB staging buffer in .bss */

static bool sd_inited = false;
static FL_DIR dirstat;
static union {
    struct fs_dir_ent ent;
    uint8_t           pad[512];
} dirent_u;

static void load_sd_dir(const char *path) {
    file_count = 0;

    if (!sd_inited) {
        sd_inited = (SD_check_support() && SD_FAT_initialize());
    }
    if (!sd_inited) {
        strcpy(files[0].name, "<SD Card Not Ready>");
        files[0].size = 0; files[0].is_dir = false;
        file_count = 1;
        return;
    }

    if (strcmp(path, "/") != 0) {
        strcpy(files[file_count].name, "..");
        files[file_count].size   = 0;
        files[file_count].is_dir = true;
        file_count++;
    }

    if (fl_opendir(path, &dirstat)) {
        while (file_count < MAX_FILES && fl_readdir(&dirstat, &dirent_u.ent) == 0) {
                if (dirent_u.ent.filename[0] == '.') continue;
                strncpy(files[file_count].name, dirent_u.ent.filename, sizeof(files[file_count].name) - 1);
                files[file_count].name[sizeof(files[file_count].name) - 1] = '\0';
                size_t nlen = strlen(files[file_count].name);
                while (nlen > 0 && files[file_count].name[nlen - 1] == ' ') {
                    files[file_count].name[--nlen] = '\0';
                }
                files[file_count].size    = dirent_u.ent.size;
                files[file_count].cluster = dirent_u.ent.cluster;
                files[file_count].is_dir  = dirent_u.ent.is_dir;
                file_count++;
        }
        fl_closedir(&dirstat);
    }
}

static void rebuild_view_lines(int pane_w) {
    view_row_count = 0;
    int text_w = pane_w - 3;
    if (text_w > 60) text_w = 60;
    if (text_w < 16) text_w = 16;

    if (view_len == 0) {
        strcpy(view_lines[0], "Select a file and press Enter");
        strcpy(view_lines[1], "or click to preview Text/Hex.");
        view_row_count = 2;
        return;
    }

    if (hex_mode) {
        view_row_count = (int)((view_len + 7U) / 8U);
        return;
    }

    uint32_t i = 0;
    while (i < view_len && view_row_count < MAX_VIEW_ROWS) {
        char *dst = view_lines[view_row_count++];
        int col = 0;
        while (i < view_len && col < text_w) {
            char c = (char)view_buf[i++];
            if (c == '\r') {
                if (i < view_len && view_buf[i] == '\n') i++;
                break;
            }
            if (c == '\n') break;
            dst[col++] = (c >= 32 && c < 127) ? c : ' ';
        }
        dst[col] = '\0';
    }
}

extern int fatfs_init(struct fatfs *fs);
extern int fatfs_sector_reader(struct fatfs *fs, uint32_t start_cluster, uint32_t offset, uint8_t *target);

static struct fatfs xtui_fs;
static bool         xtui_fs_ready = false;

static int xtui_media_read(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    SDCard *card = SD_FAT_get_sd_card();
    if (!card) return 0;
    for (uint32_t i = 0; i < sector_count; i++) {
        if (!SD_read_block(card, sector + i, buffer + (i * 512U))) return 0;
    }
    return 1;
}

static uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes) {
    if (!xtui_fs_ready) {
        memset(&xtui_fs, 0, sizeof(xtui_fs));
        xtui_fs.disk_io.read_media = xtui_media_read;
        if (fatfs_init(&xtui_fs) != 0) return 0;
        xtui_fs_ready = true;
    }

    uint32_t to_read = (file_size < max_bytes) ? file_size : max_bytes;
    uint32_t done    = 0;
    uint32_t sec     = 0;
    uint8_t  sec_buf[512];

    while (done < to_read) {
        if (!fatfs_sector_reader(&xtui_fs, cluster, sec++, sec_buf)) break;
        uint32_t chunk = to_read - done;
        if (chunk > 512U) chunk = 512U;
        memcpy(dst + done, sec_buf, chunk);
        done += chunk;
    }
    return done;
}

static void open_file_preview(const char *full_path, const dir_entry_t *ent, int right_w) {
    strncpy(active_file, full_path, sizeof(active_file) - 1);
    active_file[sizeof(active_file) - 1] = '\0';

    FILE *f = fl_fopen(full_path, "r");
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, "rb");
    }

    if (f) {
        view_len = (uint32_t)fl_fread(view_buf, 1, VIEW_BUF_SIZE, f);
        fl_fclose(f);
    } else if (ent && ent->size > 0) {
        /* Direct FAT cluster read fallback (handles 2-char extensions like .md/.c/.h) */
        view_len = read_by_cluster(ent->cluster, ent->size, view_buf, VIEW_BUF_SIZE);
    } else {
        view_len = 0;
        snprintf(view_lines[0], 64, "ERR: Cannot open file:");
        snprintf(view_lines[1], 64, "%s", full_path);
        view_row_count = 2;
        return;
    }

    if (view_len == 0) {
        snprintf(view_lines[0], 64, "File is empty (0 bytes):");
        snprintf(view_lines[1], 64, "%s", full_path);
        view_row_count = 2;
        return;
    }

    rebuild_view_lines(right_w);
}

static void file_row_cb(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user) {
    (void)user;
    if (index < 0 || index >= file_count) return;
    const dir_entry_t *e = &files[index];
    if (e->is_dir) {
        *out_attr = XTUI_ATTR(XTUI_COL_LTCYAN, XTUI_COL_BLACK);
        snprintf(out_buf, (size_t)max_len + 1, "[%s]", e->name);
    } else {
        *out_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
        snprintf(out_buf, (size_t)max_len + 1, "%-18s %6lu", e->name, (unsigned long)e->size);
    }
}

static void view_row_cb(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user) {
    (void)user;
    if (index < 0 || index >= view_row_count) return;

    if (hex_mode && view_len > 0) {
        *out_attr = XTUI_ATTR(XTUI_COL_GREEN, XTUI_COL_BLACK);
        uint32_t off = (uint32_t)index * 8U;
        char tmp[64];
        int pos = snprintf(tmp, sizeof(tmp), "%04X: ", (unsigned)off);
        for (uint32_t i = 0; i < 8; i++) {
            if (off + i < view_len) pos += snprintf(tmp + pos, sizeof(tmp) - (size_t)pos, "%02X ", view_buf[off + i]);
            else                    pos += snprintf(tmp + pos, sizeof(tmp) - (size_t)pos, "   ");
        }
        for (uint32_t i = 0; i < 8 && off + i < view_len && pos < 62; i++) {
            uint8_t c = view_buf[off + i];
            tmp[pos++] = (c >= 32 && c < 127) ? (char)c : '.';
        }
        tmp[pos] = '\0';
        snprintf(out_buf, (size_t)max_len + 1, "%s", tmp);
        return;
    }

    *out_attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
    snprintf(out_buf, (size_t)max_len + 1, "%s", view_lines[index]);
}


static void run_sd_binary(const char *full_path, const dir_entry_t *ent) {
    uint32_t total = 0;
    FILE *f = fl_fopen(full_path, "rb");
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, "rb");
    }

    if (f) {
        size_t n = 0;
        while (total < sizeof(exec_stage) &&
               (n = fl_fread(exec_stage + total, 1, 4096, f)) > 0) {
            total += (uint32_t)n;
        }
        fl_fclose(f);
    } else if (ent && ent->size > 0) {
        total = read_by_cluster(ent->cluster, ent->size, exec_stage, sizeof(exec_stage));
    } else {
        xtui_message_box("Execute Error", "Cannot open binary:", full_path);
        return;
    }

    if (total == 0) {
        xtui_message_box("Execute Error", "Empty binary file:", full_path);
        return;
    }

    char info[44];
    snprintf(info, sizeof(info), "Staged %lu bytes (exec WIP)", (unsigned long)total);
    xtui_message_box("Binary Loader [WIP]", full_path, info);
}

extern void kmain(void);
extern unsigned int _bss_start, _bss_end;

void kmain(void) {
    xtui_init();

    uint8_t cols   = xtui_cols();
    uint8_t rows   = xtui_rows();
    uint8_t left_w = (uint8_t)(cols / 2);
    uint8_t rght_w = (uint8_t)(cols - left_w);
    uint8_t pane_h = (uint8_t)(rows - 2);

    xtui_list_t left_list = {
        .x = 0, .y = 1, .w = left_w, .h = pane_h,
        .title = cur_dir, .item_count = 0,
        .top_index = 0, .sel_index = 0, .focused = true,
        .border_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK),
        .focus_attr  = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK),
        .item_attr   = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK),
        .sel_attr    = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN),
        .get_row     = file_row_cb, .user = NULL
    };

    xtui_list_t right_list = {
        .x = left_w, .y = 1, .w = rght_w, .h = pane_h,
        .title = active_file, .item_count = view_row_count,
        .top_index = 0, .sel_index = 0, .focused = false,
        .border_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK),
        .focus_attr  = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK),
        .item_attr   = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK),
        .sel_attr    = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_GREEN),
        .get_row     = view_row_cb, .user = NULL
    };

    /* Render initial empty UI frame immediately so screen is never blank */
    xtui_fill_rect(0, 0, cols, 1, ' ', XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
    xtui_puts(1, 0, "ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit",
              XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
    xtui_list_draw(&left_list);
    xtui_list_draw(&right_list);
    xtui_refresh();

    load_sd_dir(cur_dir);
    left_list.item_count = file_count;

    while (true) {
        /* Top menu bar & bottom function key strip */
        xtui_fill_rect(0, 0, cols, 1, ' ', XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
	xtui_puts(1, 0, "ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit",
	          XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));

        xtui_fill_rect(0, rows - 1, cols, 1, ' ', XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE));
        char status[110];
        snprintf(status, sizeof(status), "Dir:%s (%d) | View:%s [%s] | Arrows/Mouse:Nav  Enter:Open",
                 cur_dir, file_count, active_file, hex_mode ? "HEX" : "TXT");
        xtui_puts_clipped(1, rows - 1, cols - 2, status, XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE));

        xtui_list_draw(&left_list);
        xtui_list_draw(&right_list);
        xtui_refresh();

        xtui_event_t ev;
        while (!xtui_poll_event(&ev)) {
            mcBusywait(2000);
        }

        if (ev.type == EV_KEY_ESC || (ev.type == EV_KEY_CHAR && (ev.ch == 'q' || ev.ch == 'Q'))) {
            break;
        } else if (ev.type == EV_KEY_TAB) {
            left_list.focused  = !left_list.focused;
            right_list.focused = !right_list.focused;
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'h' || ev.ch == 'H')) {
            hex_mode = !hex_mode;
            rebuild_view_lines(rght_w);
            right_list.item_count = view_row_count;
            right_list.top_index  = 0;
            right_list.sel_index  = 0;
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'i' || ev.ch == 'I')) {
            if (left_list.sel_index < file_count) {
                char info[44];
                snprintf(info, sizeof(info), "Size: %lu bytes (%s)",
                         (unsigned long)files[left_list.sel_index].size,
                         files[left_list.sel_index].is_dir ? "Directory" : "File");
                xtui_message_box("File Properties", files[left_list.sel_index].name, info);
            }
        } else if (ev.type == EV_MOUSE_CLICK) {
            if (ev.col < left_w) {
                left_list.focused = true; right_list.focused = false;
            } else {
                left_list.focused = false; right_list.focused = true;
            }
//        }
    } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'x' || ev.ch == 'X')) {
        if (left_list.focused && left_list.sel_index < file_count && !files[left_list.sel_index].is_dir) {
            char path[96];
            if (strcmp(cur_dir, "/") == 0) snprintf(path, sizeof(path), "/%s", files[left_list.sel_index].name);
            else                           snprintf(path, sizeof(path), "%s/%s", cur_dir, files[left_list.sel_index].name);
	    run_sd_binary(path, &files[left_list.sel_index]);
        }
    } else if (ev.type == EV_KEY_CHAR && (ev.ch == '1' || ev.ch == '2')) {
        cur_drive = (uint8_t)(ev.ch - '1');
        strcpy(cur_dir, "/");
/* Drive 1: secondary SD planned */
	xtui_message_box("SD Drive", "Drive 1: active", "Drive 2: not mounted yet");

        load_sd_dir(cur_dir);
        left_list.item_count = file_count;
        left_list.top_index  = 0;
        left_list.sel_index  = 0;
    }

        bool activated = false;
        if (left_list.focused) {
            xtui_list_handle_event(&left_list, &ev, &activated);
            if (activated && left_list.sel_index < file_count) {
                const dir_entry_t *sel = &files[left_list.sel_index];
                if (sel->is_dir) {
                    if (strcmp(sel->name, "..") == 0) {
                        char *slash = strrchr(cur_dir, '/');
                        if (slash && slash != cur_dir) *slash = '\0';
                        else strcpy(cur_dir, "/");
                    } else {
                        if (strcmp(cur_dir, "/") != 0) strncat(cur_dir, "/", sizeof(cur_dir) - strlen(cur_dir) - 1);
                        strncat(cur_dir, sel->name, sizeof(cur_dir) - strlen(cur_dir) - 1);
                    }
                    load_sd_dir(cur_dir);
                    left_list.item_count = file_count;
                    left_list.top_index  = 0;
                    left_list.sel_index  = 0;
                } else {
                    char path[96];
                    if (strcmp(cur_dir, "/") == 0) snprintf(path, sizeof(path), "/%s", sel->name);
                    else                           snprintf(path, sizeof(path), "%s/%s", cur_dir, sel->name);

                    if (is_bin_file(sel->name)) {
			    run_sd_binary(path, sel);
                    } else {
                        open_file_preview(path, sel, rght_w);
                        right_list.item_count = view_row_count;
                        right_list.top_index  = 0;
                        right_list.sel_index  = 0;
                    }
                }
            }
        } else {
            xtui_list_handle_event(&right_list, &ev, &activated);
        }
    }

    xtui_shutdown();
//    _WARM_BOOT();
}
