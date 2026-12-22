#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"
#include "xtui.h"

#define MAX_FILES     256
#define VIEW_BUF_SIZE 16384
#define MAX_VIEW_ROWS 512

typedef enum {
    VIEW_TXT  = 0,
    VIEW_HEX  = 1,
    VIEW_INFO = 2
} view_mode_t;

typedef struct {
    char     name[96];
    uint32_t size;
    uint32_t cluster;
    uint16_t write_date;
    uint16_t write_time;
    bool     is_dir;
} dir_entry_t;

typedef struct {
    char     magic[4];   /* "XRAW" */
    uint16_t width;      /* 320 or 424 */
    uint16_t height;     /* 240 */
    uint8_t  reserved[8];
} xraw_header_t;

static dir_entry_t files[MAX_FILES];
static int         file_count = 0;
static char        cur_dir[64] = "/";

static uint8_t     view_buf[VIEW_BUF_SIZE];
static uint32_t    view_len = 0;
static char        view_lines[MAX_VIEW_ROWS][64];
static int         view_row_count = 0;
static view_mode_t view_mode = VIEW_TXT;
static char        active_file[64] = "(None)";

static uint16_t    xra_palette[256];
static uint16_t    xra_chunk[4096];

static const uint16_t ansi_colors[16] = {
    0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
    0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff
};

static bool has_ext_ci(const char *name, const char *ext) {
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    dot++;
    while (*dot && *ext) {
        if (toupper((unsigned char)*dot) != toupper((unsigned char)*ext)) return false;
        dot++;
        ext++;
    }
    return (*dot == '\0' && *ext == '\0');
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

#define EFP_PROG_EXIT_ADDR 0x00000490UL

static bool sd_inited = false;

extern void launch_and_return(uint8_t *entry);

static void run_sd_binary(const char *full_path, const dir_entry_t *ent) {
    uint8_t *load_addr = (uint8_t *)0x00040000UL;
    uint32_t max_bytes = 0x00040000UL;
    uint32_t total     = 0;

    FILE *f = fl_fopen(full_path, "r");
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, "r");
    }

    if (f) {
        int c = 0;
        while (total < max_bytes && (c = fl_fread(load_addr + total, 1, 512, f)) > 0) {
            total += (uint32_t)c;
        }
        fl_fclose(f);
    } else if (ent && ent->size > 0) {
        total = read_by_cluster(ent->cluster, ent->size, load_addr, max_bytes);
    } else {
        xtui_message_box("Execute Error", "Cannot open binary:", full_path);
        return;
    }

    if (total == 0) {
        xtui_message_box("Execute Error", "Empty binary file:", full_path);
        return;
    }

    xtui_shutdown();

    /* Hand off to child; resumes right here if child exits via EFP_PROG_EXIT */
    launch_and_return(load_addr);

    /* Restore Xosera text console, re-mount SD FAT state, and re-init xtui */
    while (mcCheckchar()) {
        (void)mcReadchar();
    }
    printf("\033c");
    sd_inited     = false;
    xtui_fs_ready = false;
    xtui_init();
}

static void view_xra_fullscreen(const char *full_path) {
    xv_prep();
    FILE *f = fl_fopen(full_path, "rb");
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, "rb");
    }
    if (!f) {
        xtui_message_box("XRA Viewer", "Cannot open image:", full_path);
        return;
    }

    xraw_header_t hdr;
    if (fl_fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        hdr.magic[0] != 'X' || hdr.magic[1] != 'R' ||
        hdr.magic[2] != 'A' || hdr.magic[3] != 'W' ||
        (hdr.width != 320 && hdr.width != 424) || hdr.height != 240) {
        fl_fclose(f);
        xtui_message_box("XRA Viewer", "Invalid XRAW image header:", full_path);
        return;
    }

    fl_fread(xra_palette, 1, 512, f);

    uint16_t orig_width     = xosera_vid_width();
    uint16_t orig_tile_ctrl = xreg_getw(PA_TILE_CTRL);

    uint16_t target_w = (hdr.width == 424) ? 848 : 640;
    if (xosera_vid_width() != target_w) {
        uint8_t cfg = (hdr.width == 424) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
        if (!xosera_init(cfg)) {
            fl_fclose(f);
            xtui_message_box("XRA Viewer", "Xosera mode init failed", full_path);
            return;
        }
    }

    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(PA_GFX_CTRL, 0x0080);
    xreg_setw(PB_GFX_CTRL, 0x0080);
    xreg_setw(VID_CTRL, 0x0000);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, xosera_vid_width());

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 256; i++) {
        xmem_setw_next(xra_palette[i]);
    }

    xm_setbl(SYS_CTRL, 0x0F);
    uint32_t bytes_remaining = (uint32_t)hdr.width * hdr.height;
    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);
    while (bytes_remaining > 0) {
        size_t to_read   = (bytes_remaining > 8192U) ? 8192U : bytes_remaining;
        size_t bytes_got = fl_fread(xra_chunk, 1, to_read, f);
        if (bytes_got == 0) break;
        size_t words_got = bytes_got >> 1;
        for (size_t i = 0; i < words_got; i++) {
            xm_setw(DATA, xra_chunk[i]);
        }
        bytes_remaining -= (uint32_t)bytes_got;
    }
    fl_fclose(f);

    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, hdr.width / 2);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    xwait_vblank();
    xreg_setw(PA_GFX_CTRL, 0x0065);

    (void)mcReadchar();

    /* Restore Xosera text console & re-initialize xtui shadow buffers */
    xm_setbh(SYS_CTRL, 0x07);
    xreg_setw(COPP_CTRL, 0x0000);
    xm_setbl(INT_CTRL, INT_CTRL_CLEAR_ALL_F);

    if (xosera_vid_width() != orig_width) {
        uint8_t orig_cfg = (orig_width == 848) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
        xosera_init(orig_cfg);
    }

    xwait_not_vblank();
    xwait_vblank();

    xreg_setw(VID_CTRL, 0x0008);
    xreg_setw(VID_LEFT, 0);
    xreg_setw(VID_RIGHT, xosera_vid_width());

    xreg_setw(PA_GFX_CTRL, 0x0000);
    xreg_setw(PA_TILE_CTRL, orig_tile_ctrl);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, xosera_vid_width() / 8);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);
    xreg_setw(PB_GFX_CTRL, 0x0080);

    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++) {
        xmem_setw_next(ansi_colors[i]);
    }

    while (mcCheckchar()) {
        (void)mcReadchar();
    }
    printf("\033c");
    if ((orig_tile_ctrl & 0x000FU) == 0x0007U) {
        printf("\033)\033[2J\033[H");
    }
    xtui_init();
}

//static bool sd_inited = false;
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
        files[0].size = 0; files[0].cluster = 0;
        files[0].write_date = 0; files[0].write_time = 0;
        files[0].is_dir = false;
        file_count = 1;
        return;
    }

    if (strcmp(path, "/") != 0) {
        strcpy(files[file_count].name, "..");
        files[file_count].size       = 0;
        files[file_count].cluster    = 0;
        files[file_count].write_date = 0;
        files[file_count].write_time = 0;
        files[file_count].is_dir     = true;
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
            files[file_count].size       = dirent_u.ent.size;
            files[file_count].cluster    = dirent_u.ent.cluster;
            files[file_count].write_date = dirent_u.ent.write_date;
            files[file_count].write_time = dirent_u.ent.write_time;
//	    files[file_count].write_date = 0;
//	    files[file_count].write_time = 0;
            files[file_count].is_dir     = dirent_u.ent.is_dir;
            file_count++;
        }
        fl_closedir(&dirstat);
    }
}

static void populate_file_info(const dir_entry_t *ent) {
    view_row_count = 0;
    if (!ent) {
        strcpy(view_lines[view_row_count++], "No item selected.");
        return;
    }

    snprintf(active_file, sizeof(active_file), "INFO: %s", ent->name);

    snprintf(view_lines[view_row_count++], 64, "Name: %s", ent->name);
    snprintf(view_lines[view_row_count++], 64, "Path: %s", cur_dir);

    if (ent->write_date != 0) {
        unsigned yr  = 1980U + ((ent->write_date >> 9) & 0x7FU);
        unsigned mo  = (ent->write_date >> 5) & 0x0FU;
        unsigned dy  = ent->write_date & 0x1FU;
        unsigned hr  = (ent->write_time >> 11) & 0x1FU;
        unsigned min = (ent->write_time >> 5) & 0x3FU;
        unsigned sec = (ent->write_time & 0x1FU) * 2U;
        snprintf(view_lines[view_row_count++], 64, "Date: %04u-%02u-%02u  %02u:%02u:%02u",
                 yr, mo, dy, hr, min, sec);
    }

    snprintf(view_lines[view_row_count++], 64, "Size: %lu bytes", (unsigned long)ent->size);
    snprintf(view_lines[view_row_count++], 64, "Clus: 0x%08lX", (unsigned long)ent->cluster);
    strcpy(view_lines[view_row_count++], "");

    if (ent->is_dir) {
        strcpy(view_lines[view_row_count++], "Type: FAT Directory");
        strcpy(view_lines[view_row_count++], "Act : Press Enter to open folder");
        return;
    }

    uint8_t hdr[64];
    memset(hdr, 0, sizeof(hdr));
    uint32_t got = 0;
    if (ent->size > 0 && ent->cluster != 0) {
        got = read_by_cluster(ent->cluster, ent->size, hdr, sizeof(hdr));
    }

    if (has_ext_ci(ent->name, "XRA") && got >= 8 &&
        hdr[0] == 'X' && hdr[1] == 'R' && hdr[2] == 'A' && hdr[3] == 'W') {
        uint16_t w = (uint16_t)(((uint16_t)hdr[4] << 8) | hdr[5]);
        uint16_t h = (uint16_t)(((uint16_t)hdr[6] << 8) | hdr[7]);
        strcpy(view_lines[view_row_count++], "Type: Xosera Raw Image (XRAW)");
        snprintf(view_lines[view_row_count++], 64, "Geom: %ux%u, 8-bpp (256-col)", w, h);
        strcpy(view_lines[view_row_count++], "Act : Enter = View Full-Screen");
    } else if (has_ext_ci(ent->name, "BIN")) {
        strcpy(view_lines[view_row_count++], "Type: rosco_m68k Executable");
        if (got >= 10 && hdr[4] == 0x43 && hdr[5] == 0xF9) {
            uint32_t load_addr = ((uint32_t)hdr[6] << 24) | ((uint32_t)hdr[7] << 16) |
                                 ((uint32_t)hdr[8] << 8)  | (uint32_t)hdr[9];
            snprintf(view_lines[view_row_count++], 64, "Load: 0x%08lX (_init)", (unsigned long)load_addr);
        }
        strcpy(view_lines[view_row_count++], "Act : Enter / [X] = Stage Binary");
    } else {
        const char *kind = "Data / Text File";
        if (has_ext_ci(ent->name, "MD") || has_ext_ci(ent->name, "MMD")) kind = "Markdown Document";
        else if (has_ext_ci(ent->name, "TXT")) kind = "ASCII Text File";
        else if (has_ext_ci(ent->name, "C"))   kind = "C Source File";
        else if (has_ext_ci(ent->name, "H"))   kind = "C Header File";
        else if (has_ext_ci(ent->name, "S") || has_ext_ci(ent->name, "ASM")) kind = "68k Assembly Source";
        snprintf(view_lines[view_row_count++], 64, "Type: %s", kind);

        const char *eol = "None / Binary";
        for (uint32_t i = 0; i < got; i++) {
            if (hdr[i] == '\r') {
                eol = (i + 1 < got && hdr[i + 1] == '\n') ? "CRLF (DOS)" : "CR (Mac/Atari)";
                break;
            }
            if (hdr[i] == '\n') {
                eol = "LF (Unix)";
                break;
            }
        }
        snprintf(view_lines[view_row_count++], 64, "EOL : %s", eol);
        strcpy(view_lines[view_row_count++], "Act : Enter = Text | [H] = Hex");
    }

    if (got > 0) {
        strcpy(view_lines[view_row_count++], "");
        strcpy(view_lines[view_row_count++], "Header Bytes (0x00..0x0F):");
        snprintf(view_lines[view_row_count++], 64, "%02X %02X %02X %02X %02X %02X %02X %02X",
                 hdr[0], hdr[1], hdr[2], hdr[3], hdr[4], hdr[5], hdr[6], hdr[7]);
        if (got > 8) {
            snprintf(view_lines[view_row_count++], 64, "%02X %02X %02X %02X %02X %02X %02X %02X",
                     hdr[8], hdr[9], hdr[10], hdr[11], hdr[12], hdr[13], hdr[14], hdr[15]);
        }
    }
}

static void rebuild_view_lines(int pane_w) {
    view_row_count = 0;
    int text_w = pane_w - 3;
    if (text_w > 60) text_w = 60;
    if (text_w < 16) text_w = 16;

    if (view_len == 0) {
        strcpy(view_lines[0], "Select a file and press Enter");
        strcpy(view_lines[1], "or press [I] for File Info.");
        view_row_count = 2;
        return;
    }

    if (view_mode == VIEW_HEX) {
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

    if (view_mode == VIEW_INFO) {
        view_mode = VIEW_TXT;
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
        int name_w = max_len - 8;
        if (name_w < 12) name_w = 12;
        snprintf(out_buf, (size_t)max_len + 1, "%-*.*s %7lu",
                 name_w, name_w, e->name, (unsigned long)e->size);
    }
}

static void view_row_cb(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user) {
    (void)user;
    if (index < 0 || index >= view_row_count) return;

    if (view_mode == VIEW_HEX && view_len > 0) {
        *out_attr = XTUI_ATTR(XTUI_COL_GREEN, XTUI_COL_BLACK);
        uint32_t off = (uint32_t)index * 8U;
        char tmp[64];
        int pos = snprintf(tmp, sizeof(tmp), "%04X:", (unsigned)off);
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

    *out_attr = (view_mode == VIEW_INFO) ? XTUI_ATTR(XTUI_COL_LTCYAN, XTUI_COL_BLACK)
                                         : XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
    snprintf(out_buf, (size_t)max_len + 1, "%s", view_lines[index]);
}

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

    xtui_fill_rect(0, 0, cols, 1, ' ', XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
    xtui_puts(1, 0, "ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit",
              XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
    xtui_list_draw(&left_list);
    xtui_list_draw(&right_list);
    xtui_refresh();

    load_sd_dir(cur_dir);
    left_list.item_count = file_count;
    rebuild_view_lines(rght_w);
    right_list.item_count = view_row_count;

    while (true) {
        const char *mode_tag = (view_mode == VIEW_HEX)  ? "HEX" :
                               (view_mode == VIEW_INFO) ? "INF" : "TXT";

        xtui_fill_rect(0, 0, cols, 1, ' ', XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));
        xtui_puts(1, 0, "ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit",
                  XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN));

        xtui_fill_rect(0, rows - 1, cols, 1, ' ', XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE));
        char status[110];
        snprintf(status, sizeof(status), "Dir:%s (%d) | View:%s [%s] | Arrows/Mouse:Nav  Enter:Open",
                 cur_dir, file_count, active_file, mode_tag);
        xtui_puts_clipped(1, rows - 1, cols - 2, status, XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLUE));

        xtui_list_draw(&left_list);
        xtui_list_draw(&right_list);
        xtui_refresh();

        xtui_event_t ev;
        while (!xtui_poll_event(&ev)) {
            mcBusywait(2000);
        }

        int prev_sel = left_list.sel_index;

        if (ev.type == EV_KEY_ESC || (ev.type == EV_KEY_CHAR && (ev.ch == 'q' || ev.ch == 'Q'))) {
            break;
        } else if (ev.type == EV_KEY_TAB) {
            left_list.focused  = !left_list.focused;
            right_list.focused = !right_list.focused;
    } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'h' || ev.ch == 'H')) {
        if (view_mode == VIEW_HEX) {
            view_mode = VIEW_TXT;
            rebuild_view_lines(rght_w);
        } else {
            view_mode = VIEW_HEX;
            if (left_list.focused && left_list.sel_index < file_count &&
                !files[left_list.sel_index].is_dir) {
                const dir_entry_t *sel = &files[left_list.sel_index];
                char path[160];
                if (strcmp(cur_dir, "/") == 0) snprintf(path, sizeof(path), "/%s", sel->name);
                else                           snprintf(path, sizeof(path), "%s/%s", cur_dir, sel->name);
                open_file_preview(path, sel, rght_w);
            } else {
                rebuild_view_lines(rght_w);
            }
        }
        right_list.item_count = view_row_count;
        right_list.top_index  = 0;
        right_list.sel_index  = 0;
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'i' || ev.ch == 'I')) {
            if (view_mode == VIEW_INFO) {
                view_mode = VIEW_TXT;
                rebuild_view_lines(rght_w);
            } else {
                view_mode = VIEW_INFO;
                populate_file_info((left_list.sel_index < file_count) ? &files[left_list.sel_index] : NULL);
            }
            right_list.item_count = view_row_count;
            right_list.top_index  = 0;
            right_list.sel_index  = 0;
        } else if (ev.type == EV_MOUSE_CLICK) {
            if (ev.col < left_w) {
                left_list.focused = true; right_list.focused = false;
            } else {
                left_list.focused = false; right_list.focused = true;
            }
    } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'x' || ev.ch == 'X')) {
        if (left_list.focused && left_list.sel_index < file_count && !files[left_list.sel_index].is_dir) {
            const dir_entry_t *sel = &files[left_list.sel_index];
            if (!has_ext_ci(sel->name, "BIN")) {
                xtui_message_box("Run Binary", "Not a .BIN executable:", sel->name);
            } else {
                char path[160];
                if (strcmp(cur_dir, "/") == 0) snprintf(path, sizeof(path), "/%s", sel->name);
                else                           snprintf(path, sizeof(path), "%s/%s", cur_dir, sel->name);
                run_sd_binary(path, sel);
                load_sd_dir(cur_dir);
                left_list.item_count = file_count;
            }
        }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == '1' || ev.ch == '2')) {
            strcpy(cur_dir, "/");
            load_sd_dir(cur_dir);
            left_list.item_count = file_count;
            left_list.top_index  = 0;
            left_list.sel_index  = 0;
            if (view_mode == VIEW_INFO) {
                populate_file_info((file_count > 0) ? &files[0] : NULL);
                right_list.item_count = view_row_count;
            }
        }

        bool activated = false;
        if (left_list.focused) {
            xtui_list_handle_event(&left_list, &ev, &activated);
            if (view_mode == VIEW_INFO && left_list.sel_index != prev_sel && left_list.sel_index < file_count) {
                populate_file_info(&files[left_list.sel_index]);
                right_list.item_count = view_row_count;
                right_list.top_index  = 0;
                right_list.sel_index  = 0;
            }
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
                    if (view_mode == VIEW_INFO) {
                        populate_file_info((file_count > 0) ? &files[0] : NULL);
                        right_list.item_count = view_row_count;
                    }
                } else {
                    char path[160];
                    if (strcmp(cur_dir, "/") == 0) snprintf(path, sizeof(path), "/%s", sel->name);
                    else                           snprintf(path, sizeof(path), "%s/%s", cur_dir, sel->name);

                    if (has_ext_ci(sel->name, "BIN")) {
                        run_sd_binary(path, sel);
                    } else if (has_ext_ci(sel->name, "XRA")) {
                        view_xra_fullscreen(path);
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
}
