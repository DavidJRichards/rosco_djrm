#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <machine.h>
#include <sdfat.h>
#include "xosera_m68k_api.h"
#include "xtui.h"
#include "xtui_edit.h"
#include "xtui_kermit.h"
#include "easy68k/easy68k.h"
#include "term.h"
#include "debug.h"
extern void debug_init(void);
#include "rosco_delay.h"
#include "mon_cmd.h"
#include "xedit_core.h"
#include "forth_scr_edit.h"
#include "xra_view.h"
#include "sd_part.h"
#include "rosco_args.h"

#define MAX_FILES 256
#define VIEW_BUF_SIZE 16384
#define MAX_VIEW_ROWS 512

static bool view_is_scr = false;

typedef enum { VIEW_DIR = 0, VIEW_TXT = 1, VIEW_HEX = 2, VIEW_INFO = 3, VIEW_REMOTE = 4 } view_mode_t;

typedef struct {
    char name[96];
    uint32_t size;
    uint32_t cluster;
    uint16_t write_date;
    uint16_t write_time;
    bool is_dir;
} dir_entry_t;

typedef struct {
    int part;
    char path[64];
    dir_entry_t files[MAX_FILES];
    int count;
} dir_pane_t;

static dir_pane_t left_pane = {.part = 0, .path = "/", .count = 0};
static dir_pane_t right_pane = {.part = 0, .path = "/", .count = 0};

static xtui_remote_entry_t remote_files[128];
static int remote_count = 0;
static char remote_cwd[128] = "HOST:/";
static bool remote_connected = false;
static char remote_host_addr[32] = "192.168.178.1:1649";

static uint8_t view_buf[VIEW_BUF_SIZE];
static uint32_t view_len = 0;
static char view_lines[MAX_VIEW_ROWS][256];
static uint8_t view_attrs[MAX_VIEW_ROWS];
static bool view_is_md = false;
static int view_hscroll = 0;
static int view_row_count = 0;
static view_mode_t view_mode = VIEW_DIR;
static char active_file[64] = "(None)";

static uint8_t copy_buf[16384];

extern void launch_and_return(uint8_t *entry);
extern int fatfs_init(struct fatfs *fs);
extern int fatfs_sector_reader(struct fatfs *fs, uint32_t start_cluster, uint32_t offset, uint8_t *target);

static struct fatfs xtui_fs;
static bool xtui_fs_ready = false;
static bool sd_inited = false;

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

static void build_child_path(char *out, size_t out_sz, const char *dir, const char *name) {
    if (strcmp(dir, "/") == 0)
        snprintf(out, out_sz, "/%s", name);
    else
        snprintf(out, out_sz, "%s/%s", dir, name);
}

static int xtui_media_read(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    return sd_part_read_media(sector, buffer, sector_count);
}

static bool ensure_pane_part(int part) {
    if (!sd_inited) {
        sd_inited = sd_part_init();
    }
    if (!sd_inited) return false;
    if (sd_part_current() != part) {
        if (!sd_part_mount(part)) return false;
        xtui_fs_ready = false;
    }
    return true;
}

uint32_t read_by_cluster(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes) {
    if (!xtui_fs_ready) {
        memset(&xtui_fs, 0, sizeof(xtui_fs));
        xtui_fs.disk_io.read_media = xtui_media_read;
        if (fatfs_init(&xtui_fs) != 0) return 0;
        xtui_fs_ready = true;
    }

    uint32_t to_read = (file_size < max_bytes) ? file_size : max_bytes;
    uint32_t done = 0;
    uint32_t sec = 0;
    uint8_t sec_buf[512];

    while (done < to_read) {
        if (!fatfs_sector_reader(&xtui_fs, cluster, sec++, sec_buf)) break;
        uint32_t chunk = to_read - done;
        if (chunk > 512U) chunk = 512U;
        memcpy(dst + done, sec_buf, chunk);
        done += chunk;
    }
    return done;
}

static FILE *open_sd_file(const char *full_path, const char *mode) {
    FILE *f = fl_fopen(full_path, mode);
    if (!f && full_path[0] == '/') {
        f = fl_fopen(full_path + 1, mode);
    }
    return f;
}

static bool sd_file_exists(const char *full_path) {
    FILE *f = open_sd_file(full_path, "rb");
    if (f) {
        fl_fclose(f);
        return true;
    }
    return false;
}

static bool copy_sd_file(int src_part, const char *src_path, const dir_entry_t *ent, int dst_part, const char *dst_path,
                         uint32_t *out_written) {
    if (out_written) *out_written = 0;

    if (src_part != dst_part) {
        if (!ent || ent->size > XTUI_STAGE_MAX_BYTES) return false;
        if (!ensure_pane_part(src_part)) return false;

        uint8_t *stage = (uint8_t *)XTUI_STAGE_ADDR;
        uint32_t total = 0;
        FILE *fin = open_sd_file(src_path, "rb");
        if (fin) {
            int n = 0;
            while (total < XTUI_STAGE_MAX_BYTES && (n = fl_fread(stage + total, 1, 8192, fin)) > 0) {
                total += (uint32_t)n;
            }
            fl_fclose(fin);
        } else if (ent->size > 0 && ent->cluster != 0) {
            total = read_by_cluster(ent->cluster, ent->size, stage, XTUI_STAGE_MAX_BYTES);
        } else {
            return false;
        }

        if (!ensure_pane_part(dst_part)) return false;
        FILE *fout = open_sd_file(dst_path, "wb");
        if (!fout) return false;

        uint32_t written = 0;
        while (written < total) {
            uint32_t chunk = total - written;
            if (chunk > 8192U) chunk = 8192U;
            if (fl_fwrite(stage + written, 1, (int)chunk, fout) != (int)chunk) {
                fl_fclose(fout);
                return false;
            }
            written += chunk;
        }
        fl_fclose(fout);
        if (out_written) *out_written = written;
        return true;
    }

    if (!ensure_pane_part(src_part)) return false;
    FILE *fin = open_sd_file(src_path, "rb");
    FILE *fout = open_sd_file(dst_path, "wb");
    if (!fout) {
        if (fin) fl_fclose(fin);
        return false;
    }

    uint32_t written = 0;
    if (fin) {
        int n = 0;
        while ((n = fl_fread(copy_buf, 1, sizeof(copy_buf), fin)) > 0) {
            if (fl_fwrite(copy_buf, 1, (size_t)n, fout) != n) {
                fl_fclose(fin);
                fl_fclose(fout);
                return false;
            }
            written += (uint32_t)n;
        }
        fl_fclose(fin);
    } else if (ent && ent->size > 0 && ent->cluster != 0) {
        if (!xtui_fs_ready) {
            memset(&xtui_fs, 0, sizeof(xtui_fs));
            xtui_fs.disk_io.read_media = xtui_media_read;
            if (fatfs_init(&xtui_fs) != 0) {
                fl_fclose(fout);
                return false;
            }
            xtui_fs_ready = true;
        }
        uint32_t sec = 0;
        uint8_t sec_buf[512];
        while (written < ent->size) {
            if (!fatfs_sector_reader(&xtui_fs, ent->cluster, sec++, sec_buf)) break;
            uint32_t chunk = ent->size - written;
            if (chunk > 512U) chunk = 512U;
            if (fl_fwrite(sec_buf, 1, chunk, fout) != (int)chunk) {
                fl_fclose(fout);
                return false;
            }
            written += chunk;
        }
    } else {
        fl_fclose(fout);
        return false;
    }

    fl_fclose(fout);
    if (out_written) *out_written = written;
    return true;
}

static void run_sd_binary(int part, const char *full_path, const dir_entry_t *ent, const char *cmd_args) {
    uint8_t *load_addr = (uint8_t *)XTUI_STAGE_ADDR;
    uint32_t max_bytes = XTUI_STAGE_MAX_BYTES;
    uint32_t total = 0;

    ensure_pane_part(part);
    FILE *f = open_sd_file(full_path, "rb");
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

    bool was_60 = (xtui_rows() == 60);
    ensure_pane_part(0);
    xtui_shutdown();
    rosco_set_args_from_cmdline(ent ? ent->name : full_path, cmd_args ? cmd_args : "");
    launch_and_return(load_addr);
    while (mcCheckInput()) {
        (void)mcInputchar();
    }
    printf("\033c");
    if (was_60) {
        printf("\033)\033[2J\033[H");
    }
    xtui_init();
}

static FL_DIR dirstat;
static union {
    struct fs_dir_ent ent;
    uint8_t pad[512];
} dirent_u;

static void load_dir_pane(dir_pane_t *dp) {
    dp->count = 0;

    if (!ensure_pane_part(dp->part)) {
        strcpy(dp->files[0].name, "<SD Partition Not Ready>");
        dp->files[0].size = 0;
        dp->files[0].cluster = 0;
        dp->files[0].write_date = 0;
        dp->files[0].write_time = 0;
        dp->files[0].is_dir = false;
        dp->count = 1;
        return;
    }
    if (!sd_inited) {
        sd_inited = (SD_check_support() && SD_FAT_initialize());
    }
    if (!sd_inited) {
        strcpy(dp->files[0].name, "<SD Card Not Ready>");
        dp->files[0].size = 0;
        dp->files[0].cluster = 0;
        dp->files[0].write_date = 0;
        dp->files[0].write_time = 0;
        dp->files[0].is_dir = false;
        dp->count = 1;
        return;
    }

    if (strcmp(dp->path, "/") != 0) {
        strcpy(dp->files[dp->count].name, "..");
        dp->files[dp->count].size = 0;
        dp->files[dp->count].cluster = 0;
        dp->files[dp->count].write_date = 0;
        dp->files[dp->count].write_time = 0;
        dp->files[dp->count].is_dir = true;
        dp->count++;
    }

    if (fl_opendir(dp->path, &dirstat)) {
        while (dp->count < MAX_FILES && fl_readdir(&dirstat, &dirent_u.ent) == 0) {
            if (dirent_u.ent.filename[0] == '.') continue;
            strncpy(dp->files[dp->count].name, dirent_u.ent.filename, sizeof(dp->files[dp->count].name) - 1);
            dp->files[dp->count].name[sizeof(dp->files[dp->count].name) - 1] = '\0';
            size_t nlen = strlen(dp->files[dp->count].name);
            while (nlen > 0 && dp->files[dp->count].name[nlen - 1] == ' ') {
                dp->files[dp->count].name[--nlen] = '\0';
            }
            dp->files[dp->count].size = dirent_u.ent.size;
            dp->files[dp->count].cluster = dirent_u.ent.cluster;
            dp->files[dp->count].write_date = dirent_u.ent.write_date;
            dp->files[dp->count].write_time = dirent_u.ent.write_time;
            dp->files[dp->count].is_dir = dirent_u.ent.is_dir;
            dp->count++;
        }
        fl_closedir(&dirstat);
    }
}

static void populate_file_info(const char *dir_path, const dir_entry_t *ent) {
    view_row_count = 0;
    if (!ent) {
        strcpy(view_lines[view_row_count++], "No item selected.");
        return;
    }

    snprintf(active_file, sizeof(active_file), "INFO: %s", ent->name);

    snprintf(view_lines[view_row_count++], 64, "Name: %s", ent->name);
    snprintf(view_lines[view_row_count++], 64, "Path: %s", dir_path);

    if (ent->write_date != 0) {
        unsigned yr = 1980U + ((ent->write_date >> 9) & 0x7FU);
        unsigned mo = (ent->write_date >> 5) & 0x0FU;
        unsigned dy = ent->write_date & 0x1FU;
        unsigned hr = (ent->write_time >> 11) & 0x1FU;
        unsigned min = (ent->write_time >> 5) & 0x3FU;
        unsigned sec = (ent->write_time & 0x1FU) * 2U;
        snprintf(view_lines[view_row_count++], 64, "Date: %04u-%02u-%02u  %02u:%02u:%02u", yr, mo, dy, hr, min, sec);
    } else {
        strcpy(view_lines[view_row_count++], "Date: (No FAT timestamp)");
    }

    snprintf(view_lines[view_row_count++], 64, "Size: %lu bytes", (unsigned long)ent->size);
    snprintf(view_lines[view_row_count++], 64, "Clus: 0x%08lX", (unsigned long)ent->cluster);
    strcpy(view_lines[view_row_count++], "");

    if (ent->is_dir) {
        strcpy(view_lines[view_row_count++], "Type: FAT Directory");
        strcpy(view_lines[view_row_count++], "Act : Enter=Open  D=Delete");
        return;
    }

    uint8_t hdr[64];
    memset(hdr, 0, sizeof(hdr));
    uint32_t got = 0;
    if (ent->size > 0 && ent->cluster != 0) {
        got = read_by_cluster(ent->cluster, ent->size, hdr, sizeof(hdr));
    }

    if (has_ext_ci(ent->name, "XRA") && got >= 8 && hdr[0] == 'X' && hdr[1] == 'R' && hdr[2] == 'A' && hdr[3] == 'W') {
        uint16_t w = (uint16_t)(((uint16_t)hdr[4] << 8) | hdr[5]);
        uint16_t h = (uint16_t)(((uint16_t)hdr[6] << 8) | hdr[7]);
        strcpy(view_lines[view_row_count++], "Type: Xosera Raw Image (XRAW)");
        snprintf(view_lines[view_row_count++], 64, "Geom: %ux%u, 8-bpp (256-col)", w, h);
        strcpy(view_lines[view_row_count++], "Act : Enter=View Full-Screen");
    } else if (has_ext_ci(ent->name, "BIN")) {
        strcpy(view_lines[view_row_count++], "Type: rosco_m68k Executable");
        if (got >= 10 && hdr[4] == 0x43 && hdr[5] == 0xF9) {
            uint32_t load_addr =
                ((uint32_t)hdr[6] << 24) | ((uint32_t)hdr[7] << 16) | ((uint32_t)hdr[8] << 8) | (uint32_t)hdr[9];
            snprintf(view_lines[view_row_count++], 64, "Load: 0x%08lX (_init)", (unsigned long)load_addr);
        }
        strcpy(view_lines[view_row_count++], "Act : Enter/[X]=Run  [H]=Hex");
    } else {
        const char *kind = "Data / Text File";
        if (has_ext_ci(ent->name, "MD") || has_ext_ci(ent->name, "MMD"))
            kind = "Markdown Document";
        else if (has_ext_ci(ent->name, "TXT"))
            kind = "ASCII Text File";
        else if (has_ext_ci(ent->name, "C"))
            kind = "C Source File";
        else if (has_ext_ci(ent->name, "H"))
            kind = "C Header File";
        else if (has_ext_ci(ent->name, "S") || has_ext_ci(ent->name, "ASM"))
            kind = "68k Assembly Source";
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
        strcpy(view_lines[view_row_count++], "Act : Enter=Text  H=Hex");
    }

    if (got > 0) {
        strcpy(view_lines[view_row_count++], "");
        strcpy(view_lines[view_row_count++], "Header Bytes (0x00..0x0F):");
        snprintf(view_lines[view_row_count++], 64, "%02X %02X %02X %02X %02X %02X %02X %02X", hdr[0], hdr[1], hdr[2],
                 hdr[3], hdr[4], hdr[5], hdr[6], hdr[7]);
        if (got > 8) {
            snprintf(view_lines[view_row_count++], 64, "%02X %02X %02X %02X %02X %02X %02X %02X", hdr[8], hdr[9],
                     hdr[10], hdr[11], hdr[12], hdr[13], hdr[14], hdr[15]);
        }
    }
}

/* Read next character from view_buf, translating UTF-8 box-drawing & punctuation to CP437 */
static uint8_t next_view_cp437(uint32_t *idx) {
    uint32_t i = *idx;
    if (i >= view_len) return 0;
    uint8_t c = view_buf[i++];

    /* UTF-8 3-byte sequences: 0xE2 0x94/0x95 xx (Box Drawing) & 0xE2 0x80 xx (Dashes/Bullets/Quotes) */
    if (c == 0xE2U && i + 1 < view_len) {
        uint8_t b1 = view_buf[i];
        uint8_t b2 = view_buf[i + 1];
        if (b1 == 0x94U || b1 == 0x95U) {
            *idx = i + 2;
            uint16_t code = ((uint16_t)b1 << 8) | b2;
            switch (code) {
            case 0x9480U:
            case 0x9481U:
                return 0xF4U; /* ─ */
            case 0x9590U:
                return 0xFAU; /* ═ */
            case 0x9482U:
            case 0x9483U:
                return 0xF5U; /* │ */
            case 0x9591U:
                return 0xFBU; /* ║ */
            case 0x948CU:
                return 0xF0U; /* ┌ */
            case 0x9594U:
                return 0xF6U; /* ╔ */
            case 0x9490U:
                return 0xF1U; /* ┐ */
            case 0x9597U:
                return 0xF7U; /* ╗ */
            case 0x9494U:
                return 0xF2U; /* └ */
            case 0x959AU:
                return 0xF8U; /* ╚ */
            case 0x9498U:
                return 0xF3U; /* ┘ */
            case 0x959DU:
                return 0xF9U; /* ╝ */
            default:
                return '+'; /* ├ ┤ ┬ ┴ ┼ */
            }
        }
        if (b1 == 0x80U) {
            *idx = i + 2;
            if (b2 == 0x93U || b2 == 0x94U) return '-';  /* – — */
            if (b2 == 0x98U || b2 == 0x99U) return '\''; /* ‘ ’ */
            if (b2 == 0x9CU || b2 == 0x9DU) return '"';  /* “ ” */
            if (b2 == 0xA2U) return '*';                 /* • */
            return ' ';
        }
    }

    /* Skip remaining UTF-8 continuation bytes */
    if ((c & 0xC0U) == 0x80U) {
        *idx = i;
        return 0;
    }

    *idx = i;
    /* Preserve printable ASCII (32..126) and CP437 extended characters (128..254) */
    if ((c >= 32U && c < 127U) || (c >= 128U && c < 255U)) return c;
    return ' ';
}

static void format_md_inline(const char *src, char *dst, int max_w) {
    int si = 0, di = 0;
    while (src[si] != '\0' && di < max_w) {
        if ((src[si] == '*' && src[si + 1] == '*') || (src[si] == '_' && src[si + 1] == '_')) {
            si += 2;
            continue;
        }
        if (src[si] == '*' || src[si] == '`') {
            si++;
            continue;
        }
        if (src[si] == '[') {
            const char *close_b = strchr(src + si + 1, ']');
            if (close_b && close_b[1] == '(') {
                const char *close_p = strchr(close_b + 2, ')');
                if (close_p) {
                    const char *p = src + si + 1;
                    while (p < close_b && di < max_w) {
                        dst[di++] = *p++;
                    }
                    si = (int)(close_p - src) + 1;
                    continue;
                }
            }
        }
        dst[di++] = src[si++];
    }
    dst[di] = '\0';
}

/* Word-wrap text into view_lines with first_prefix on line 0 and cont_prefix on wrapped lines */
static void emit_wrapped_md(const char *text, int text_w, const char *first_prefix, const char *cont_prefix,
                            uint8_t attr) {
    int p1_len = (int)strlen(first_prefix);
    int p2_len = (int)strlen(cont_prefix);
    int clen = (int)strlen(text);
    int pos = 0;
    bool first = true;

    if (clen == 0 && view_row_count < MAX_VIEW_ROWS) {
        snprintf(view_lines[view_row_count], 256, "%s", first_prefix);
        view_attrs[view_row_count++] = attr;
        return;
    }

    while (pos < clen && view_row_count < MAX_VIEW_ROWS) {
        const char *pfx = first ? first_prefix : cont_prefix;
        int plen = first ? p1_len : p2_len;
        int avail = text_w - plen;
        if (avail < 12) avail = 12;

        int rem = clen - pos;
        int take = (rem <= avail) ? rem : avail;
        if (rem > avail) {
            int sp = take;
            while (sp > 6 && text[pos + sp] != ' ')
                sp--;
            if (sp > 6) take = sp;
        }

        char *dst = view_lines[view_row_count];
        memcpy(dst, pfx, (size_t)plen);
        memcpy(dst + plen, text + pos, (size_t)take);
        dst[plen + take] = '\0';
        view_attrs[view_row_count++] = attr;

        pos += take;
        while (text[pos] == ' ')
            pos++;
        first = false;
    }
}

static bool is_md_table_sep(const char *s) {
    bool has_dash = false;
    while (*s) {
        if (*s == '-')
            has_dash = true;
        else if (*s != '|' && *s != ':' && *s != ' ')
            return false;
        s++;
    }
    return has_dash;
}

static void render_md_table_row(const char *raw_line, char *out_dst, int text_w, bool is_sep) {
    char cells[8][96];
    int col_w[8];
    int ncols = 0;
    const char *p = raw_line;
    while (*p == ' ')
        p++;
    if (*p == '|') p++;

    while (*p && ncols < 8) {
        const char *bar = strchr(p, '|');
        int raw_len = bar ? (int)(bar - p) : (int)strlen(p);
        int s0 = 0, s1 = raw_len;
        while (s0 < s1 && p[s0] == ' ')
            s0++;
        while (s1 > s0 && p[s1 - 1] == ' ')
            s1--;

        char tmp[128];
        int tlen = s1 - s0;
        if (tlen > 127) tlen = 127;
        memcpy(tmp, p + s0, (size_t)tlen);
        tmp[tlen] = '\0';

        format_md_inline(tmp, cells[ncols], 95);
        int w = (int)strlen(cells[ncols]);
        if (w < 4) w = 4;
        col_w[ncols] = w;
        ncols++;
        if (!bar) break;
        p = bar + 1;
        const char *chk = p;
        while (*chk == ' ')
            chk++;
        if (*chk == '\0') break;
    }

    if (ncols <= 0) {
        out_dst[0] = '\0';
        return;
    }

    /* Ensure total table width is at least text_w and never exceeds 255 */
    int total_w = (ncols - 1) * 3;
    for (int c = 0; c < ncols; c++)
        total_w += col_w[c];
    if (total_w < text_w) {
        col_w[ncols - 1] += (text_w - total_w);
    }

    int pos = 0;
    for (int c = 0; c < ncols && pos < 254; c++) {
        if (c > 0 && pos + 3 <= 254) {
            if (is_sep) {
                out_dst[pos++] = '\xC4'; /* ─ */
                out_dst[pos++] = '\xC5'; /* ┼ */
                out_dst[pos++] = '\xC4'; /* ─ */
            } else {
                out_dst[pos++] = ' ';
                out_dst[pos++] = '\xB3'; /* │ */
                out_dst[pos++] = ' ';
            }
        }
        int rem = 254 - pos;
        int w = (col_w[c] < rem) ? col_w[c] : rem;
        if (is_sep) {
            memset(out_dst + pos, '\xC4', (size_t)w);
            pos += w;
        } else {
            int clen = (int)strlen(cells[c]);
            int copy = (clen < w) ? clen : w;
            memcpy(out_dst + pos, cells[c], (size_t)copy);
            if (copy < w) memset(out_dst + pos + copy, ' ', (size_t)(w - copy));
            pos += w;
        }
    }
    out_dst[pos] = '\0';
}

static void rebuild_view_lines(int pane_w) {
    view_row_count = 0;
    view_hscroll = 0;
    int text_w = pane_w - 3;
    if (text_w > 60) text_w = 60;
    if (text_w < 16) text_w = 16;

    if (view_len == 0) {
        strcpy(view_lines[0], "Press [V] for Dual-Dir mode,");
        strcpy(view_lines[1], "or Enter on a file to view.");
        view_attrs[0] = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
        view_attrs[1] = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
        view_row_count = 2;
        return;
    }

    if (view_mode == VIEW_HEX) {
        view_row_count = (int)((view_len + 7U) / 8U);
        return;
    }

    view_is_md = (has_ext_ci(active_file, "MD") || has_ext_ci(active_file, "MMD"));
    view_is_scr = has_ext_ci(active_file, "SCR");
    bool in_code_block = false;
    bool in_table = false;
    int scr_line_idx = 0;

    uint32_t i = 0;
    while (i < view_len && view_row_count < MAX_VIEW_ROWS) {
        if (view_is_scr) {
            if ((scr_line_idx % 16) == 0 && view_row_count < MAX_VIEW_ROWS) {
                snprintf(view_lines[view_row_count], 256,
                         "\xC4\xC4 SCR #%d "
                         "\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4"
                         "\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4",
                         scr_line_idx / 16);
                view_attrs[view_row_count++] = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK);
                if (view_row_count >= MAX_VIEW_ROWS) break;
            }
            char *dst = view_lines[view_row_count];
            view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
            view_row_count++;
            int col = snprintf(dst, 256, "%02d: ", scr_line_idx % 16);
            while (i < view_len) {
                uint8_t raw_b = view_buf[i];
                if (raw_b == '\r') {
                    i++;
                    if (i < view_len && view_buf[i] == '\n') i++;
                    break;
                }
                if (raw_b == '\n') {
                    i++;
                    break;
                }
                uint8_t ch = next_view_cp437(&i);
                if (ch != 0 && col < 254) dst[col++] = (char)ch;
            }
            dst[col] = '\0';
            scr_line_idx++;
            continue;
        }

        if (!view_is_md) {
            char *dst = view_lines[view_row_count];
            view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
            view_row_count++;
            int col = 0;
            while (i < view_len) {
                uint8_t raw_b = view_buf[i];
                if (raw_b == '\r') {
                    i++;
                    if (i < view_len && view_buf[i] == '\n') i++;
                    break;
                }
                if (raw_b == '\n') {
                    i++;
                    break;
                }
                uint8_t ch = next_view_cp437(&i);
                if (ch != 0 && col < 254) dst[col++] = (char)ch;
            }
            dst[col] = '\0';
            continue;
        }

        /* Read one full source line (up to 511 chars) with UTF-8 -> CP437 translation */
        char raw[512];
        int rlen = 0;
        while (i < view_len) {
            uint8_t raw_b = view_buf[i];
            if (raw_b == '\r') {
                i++;
                if (i < view_len && view_buf[i] == '\n') i++;
                break;
            }
            if (raw_b == '\n') {
                i++;
                break;
            }
            uint8_t ch = next_view_cp437(&i);
            if (ch != 0 && rlen < 510) {
                raw[rlen++] = (char)ch;
            }
        }
        raw[rlen] = '\0';

        int lead = 0;
        while (raw[lead] == ' ')
            lead++;

        /* Fenced code block toggle: ``` */
        if (strncmp(raw + lead, "```", 3) == 0) {
            in_code_block = !in_code_block;
            continue;
        }

        if (in_code_block) {
            char *dst = view_lines[view_row_count];
            view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_LTGREEN, XTUI_COL_BLACK);
            view_row_count++;
            snprintf(dst, 256, "  %s", raw);
            continue;
        }

        /* Horizontal rule: --- or *** or ___ */
        if (rlen - lead >= 3 && (raw[lead] == '-' || raw[lead] == '*' || raw[lead] == '_')) {
            char rc = raw[lead];
            bool all_rule = true;
            for (int k = lead; k < rlen; k++) {
                if (raw[k] != rc && raw[k] != ' ') {
                    all_rule = false;
                    break;
                }
            }
            if (all_rule) {
                char *dst = view_lines[view_row_count];
                view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_GRAY, XTUI_COL_BLACK);
                view_row_count++;
                memset(dst, '\xC4', (size_t)text_w);
                dst[text_w] = '\0';
                continue;
            }
        }

        /* Headings: # H1, ## H2, ### H3+ */
        if (raw[lead] == '#') {
            int lvl = 0;
            while (raw[lead + lvl] == '#')
                lvl++;
            if (raw[lead + lvl] == ' ' || raw[lead + lvl] == '\0') {
                int hstart = lead + lvl;
                while (raw[hstart] == ' ')
                    hstart++;
                char clean[128];
                format_md_inline(raw + hstart, clean, text_w);

                uint8_t hattr = (lvl == 1)   ? XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK)
                                : (lvl == 2) ? XTUI_ATTR(XTUI_COL_LTCYAN, XTUI_COL_BLACK)
                                             : XTUI_ATTR(XTUI_COL_LTGREEN, XTUI_COL_BLACK);
                strncpy(view_lines[view_row_count], clean, (size_t)text_w);
                view_lines[view_row_count][text_w] = '\0';
                view_attrs[view_row_count] = hattr;
                view_row_count++;

                if ((lvl == 1 || lvl == 2) && view_row_count < MAX_VIEW_ROWS) {
                    int ulen = (int)strlen(clean);
                    if (ulen > text_w) ulen = text_w;
                    char uline[128];
                    memset(uline, (lvl == 1) ? '=' : '-', (size_t)ulen);
                    uline[ulen] = '\0';
                    strcpy(view_lines[view_row_count], uline);
                    view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_GRAY, XTUI_COL_BLACK);
                    view_row_count++;
                }
                continue;
            }
        }

        /* Blockquotes: > text (wrapped with vertical CP437 bar) */
        if (raw[lead] == '>' && (raw[lead + 1] == ' ' || raw[lead + 1] == '\0')) {
            char clean[480];
            format_md_inline(raw + lead + (raw[lead + 1] == ' ' ? 2 : 1), clean, sizeof(clean) - 1);
            emit_wrapped_md(clean, text_w, "\xB3 ", "\xB3 ", XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK));
            continue;
        }

        /* Bullet lists: - item, * item, + item (wrapped with hanging indent) */
        if ((raw[lead] == '-' || raw[lead] == '*' || raw[lead] == '+') && raw[lead + 1] == ' ') {
            char clean[480];
            format_md_inline(raw + lead + 2, clean, sizeof(clean) - 1);
            emit_wrapped_md(clean, text_w, "  * ", "    ", XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK));
            continue;
        }

        /* Markdown pipe tables: | Col1 | Col2 | */
        if (raw[lead] == '|' && strchr(raw + lead + 1, '|') != NULL) {
            bool is_sep = is_md_table_sep(raw + lead);
            render_md_table_row(raw + lead, view_lines[view_row_count], text_w, is_sep);
            if (is_sep) {
                view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_GRAY, XTUI_COL_BLACK);
            } else if (!in_table) {
                view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK);
            } else {
                view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
            }
            view_row_count++;
            in_table = true;
            continue;
        }
        in_table = false;

        /* Regular paragraph line */
        char clean[480];
        format_md_inline(raw, clean, sizeof(clean) - 1);
        if (clean[0] == '\0') {
            view_lines[view_row_count][0] = '\0';
            view_attrs[view_row_count] = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
            view_row_count++;
            continue;
        }
        emit_wrapped_md(clean, text_w, "", "", XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK));
    }
}

static void open_file_preview(int part, const char *full_path, const dir_entry_t *ent, int right_w) {
    strncpy(active_file, full_path, sizeof(active_file) - 1);
    active_file[sizeof(active_file) - 1] = '\0';

    ensure_pane_part(part);
    FILE *f = open_sd_file(full_path, "rb");
    if (f) {
        int n = fl_fread(view_buf, 1, VIEW_BUF_SIZE, f);
        view_len = (n > 0) ? (uint32_t)n : 0U;
        fl_fclose(f);
        //    }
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

    if (view_mode == VIEW_DIR || view_mode == VIEW_INFO) {
        view_mode = VIEW_TXT;
    }
    rebuild_view_lines(right_w);
}

static void render_dir_entry(const dir_entry_t *e, char *out_buf, int max_len, uint8_t *out_attr) {
    if (e->is_dir) {
        *out_attr = XTUI_ATTR(XTUI_COL_LTCYAN, XTUI_COL_BLACK);
        snprintf(out_buf, (size_t)max_len + 1, "[%s]", e->name);
    } else {
        *out_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK);
        int name_w = max_len - 8;
        if (name_w < 12) name_w = 12;
        snprintf(out_buf, (size_t)max_len + 1, "%-*.*s %7lu", name_w, name_w, e->name, (unsigned long)e->size);
    }
}

static void left_row_cb(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user) {
    (void)user;
    if (index < 0 || index >= left_pane.count) return;
    render_dir_entry(&left_pane.files[index], out_buf, max_len, out_attr);
}

static void right_row_cb(int index, char *out_buf, int max_len, uint8_t *out_attr, void *user) {
    (void)user;
    if (view_mode == VIEW_DIR) {
        if (index < 0 || index >= right_pane.count) return;
        render_dir_entry(&right_pane.files[index], out_buf, max_len, out_attr);
        return;
    }

    if (view_mode == VIEW_REMOTE) {
        if (index < 0 || index >= remote_count) return;
        const xtui_remote_entry_t *re = &remote_files[index];
        if (re->is_dir) {
            *out_attr = XTUI_ATTR(XTUI_COL_LTGREEN, XTUI_COL_BLACK);
            snprintf(out_buf, (size_t)max_len + 1, "[%s]", re->name);
        } else {
            *out_attr = XTUI_ATTR(XTUI_COL_WHITE, XTUI_COL_BLACK);
            int name_w = max_len - 8;
            if (name_w < 12) name_w = 12;
            snprintf(out_buf, (size_t)max_len + 1, "%-*.*s %7lu", name_w, name_w, re->name, (unsigned long)re->size);
        }
        return;
    }

    if (index < 0 || index >= view_row_count) return;

    *out_attr = (view_mode == VIEW_INFO) ? XTUI_ATTR(XTUI_COL_LTCYAN, XTUI_COL_BLACK) : view_attrs[index];
    const char *line = view_lines[index];
    int len = (int)strlen(line);
    if (view_hscroll > 0) {
        line = (view_hscroll < len) ? (line + view_hscroll) : "";
    }
    snprintf(out_buf, (size_t)max_len + 1, "%s", line);
}

static void navigate_dir(dir_pane_t *dp, xtui_list_t *lst, const char *subdir) {
    if (strcmp(subdir, "..") == 0) {
        char *slash = strrchr(dp->path, '/');
        if (slash && slash != dp->path)
            *slash = '\0';
        else
            strcpy(dp->path, "/");
    } else {
        if (strcmp(dp->path, "/") != 0) {
            strncat(dp->path, "/", sizeof(dp->path) - strlen(dp->path) - 1);
        }
        strncat(dp->path, subdir, sizeof(dp->path) - strlen(dp->path) - 1);
    }
    load_dir_pane(dp);
    lst->item_count = dp->count;
    lst->top_index = 0;
    lst->sel_index = 0;
}

static void draw_menu_bar(int cols) {
    static const struct {
        char key;
        const char *rest;
    } items[] = {{'C', "opy "}, {'M', "ove "}, {'D', "el "},  {'R', "en "},  {'K', "Dir "}, {'N', "ew "},
                 {'E', "dit "}, {'G', "et "},  {'S', "end "}, {'V', "iew "}, {'H', "ex "},  {'I', "nfo "},
                 {'O', "nl "},  {'P', "rt "},  {'!', "Sh "},  {'Q', "uit"}};

    uint8_t bar_attr = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t key_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN);
    int x = 1;

    xtui_fill_rect(0, 0, cols, 1, ' ', bar_attr);
    for (int i = 0; i < (int)(sizeof(items) / sizeof(items[0])); i++) {
        if (x >= cols - 1) break;
        xtui_putc(x++, 0, items[i].key, key_attr);
        const char *p = items[i].rest;
        while (*p && x < cols - 1) {
            xtui_putc(x++, 0, *p++, bar_attr);
        }
    }
}

static void draw_bar_str(int *x, int y, int max_x, const char *s, uint8_t attr) {
    while (*s && *x < max_x) {
        xtui_putc((*x)++, y, *s++, attr);
    }
}

static void draw_bar_key(int *x, int y, int max_x, const char *key, const char *label, uint8_t key_attr,
                         uint8_t bar_attr) {
    draw_bar_str(x, y, max_x, key, key_attr);
    draw_bar_str(x, y, max_x, label, bar_attr);
}

static void draw_status_bar(int cols, int rows, bool right_is_dir, const char *mode_tag) {
    uint8_t bar_attr = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN);
    uint8_t key_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_CYAN);
    int y = rows - 1;
    int max_x = cols - 1;
    int x = 1;
    char seg[96];

    xtui_fill_rect(0, y, cols, 1, ' ', bar_attr);

    if (right_is_dir) {
        snprintf(seg, sizeof(seg), "L:%s (%d) | R:%s (%d) | ", left_pane.path, left_pane.count, right_pane.path,
                 right_pane.count);
        draw_bar_str(&x, y, max_x, seg, bar_attr);
        draw_bar_key(&x, y, max_x, "Tab", ":Pane ", key_attr, bar_attr);
        draw_bar_key(&x, y, max_x, "Ent", ":Open ", key_attr, bar_attr);
        draw_bar_key(&x, y, max_x, "X", ":Run", key_attr, bar_attr);
    } else {
        snprintf(seg, sizeof(seg), "L:%s (%d) | %s (%s) | ", left_pane.path, left_pane.count, active_file, mode_tag);
        draw_bar_str(&x, y, max_x, seg, bar_attr);
        draw_bar_key(&x, y, max_x, "V", ":Dir ", key_attr, bar_attr);
        draw_bar_key(&x, y, max_x, "H", ":Hex ", key_attr, bar_attr);
        draw_bar_key(&x, y, max_x, "I", ":Info", key_attr, bar_attr);
    }
}

void xtui_rom_mon_shell(void) {
    static bool mon_hw_inited = false;
    bool was_60 = (xtui_rows() == 60);
    xtui_shutdown();

    if (!mon_hw_inited) {
        rdelay_calibrate();
        debug_init();
        mon_hw_inited = true;
    }

    mon_state_t mst;
    mon_init(&mst);
    e68SetDisplayOpt(E68K_DISPLAY_PROMPT_OFF);
    e68SetEcho(true);
    e68Println("xtui Monitor Shell ('?' for help, 'q' to return)");

    char cmd_buf[256];
    while (!mst.quit_requested) {
        e68Print("xtui> ");
        uint16_t clen = mon_readline(cmd_buf, sizeof(cmd_buf));
        if (clen >= sizeof(cmd_buf)) clen = sizeof(cmd_buf) - 1;
        cmd_buf[clen] = '\0';
        (void)mon_exec_line(&mst, cmd_buf);
    }

    while (mcCheckchar()) {
        (void)mcReadchar();
    }
    printf("\033c");
    if (was_60) {
        printf("\033)\033[2J\033[H");
    }
    xtui_init();
}

#if 0
static void refresh_remote_cwd(void) {
    char raw_pwd[120];
    if (xtui_kermit_remote_pwd(raw_pwd, sizeof(raw_pwd))) {
        snprintf(remote_cwd, sizeof(remote_cwd), "HOST:%s", raw_pwd);
        mcBusywait(100000);
    }
}
#endif

static void set_remote_title_from_pwd(const char *pwd) {
    if (pwd && pwd[0] != '\0') {
        snprintf(remote_cwd, sizeof(remote_cwd), "HOST:%s", pwd);
    }
}

static void load_xtui_cfg(void) {
    ensure_pane_part(0);
    FILE *f = open_sd_file("/XTUI.CFG", "rb");
    if (!f) return;
    char buf[64];
    int n = fl_fread(buf, 1, sizeof(buf) - 1, f);
    fl_fclose(f);
    if (n <= 0) return;
    buf[n] = '\0';
    for (int i = 0; buf[i] != '\0'; i++) {
        if (buf[i] == '\r' || buf[i] == '\n') {
            buf[i] = '\0';
            break;
        }
    }
    if (buf[0] != '\0') {
        strncpy(remote_host_addr, buf, sizeof(remote_host_addr) - 1);
        remote_host_addr[sizeof(remote_host_addr) - 1] = '\0';
    }
}

static void save_xtui_cfg(void) {
    ensure_pane_part(0);
    FILE *f = open_sd_file("/XTUI.CFG", "wb");
    if (!f) return;
    fl_fwrite(remote_host_addr, 1, (int)strlen(remote_host_addr), f);
    fl_fwrite("\n", 1, 1, f);
    fl_fclose(f);
}

void kmain(void) {
    xtui_init();
    load_xtui_cfg();

    uint8_t cols = xtui_cols();
    uint8_t rows = xtui_rows();
    uint8_t left_w = (uint8_t)(cols / 2);
    uint8_t rght_w = (uint8_t)(cols - left_w);
    uint8_t pane_h = (uint8_t)(rows - 2);

    xtui_list_t left_list = {.x = 0,
                             .y = 1,
                             .w = left_w,
                             .h = pane_h,
                             .title = left_pane.path,
                             .item_count = 0,
                             .top_index = 0,
                             .sel_index = 0,
                             .focused = true,
                             .border_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK),
                             .focus_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK),
                             .item_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK),
                             .sel_attr = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_CYAN),
                             .get_row = left_row_cb,
                             .user = NULL};

    xtui_list_t right_list = {.x = left_w,
                              .y = 1,
                              .w = rght_w,
                              .h = pane_h,
                              .title = right_pane.path,
                              .item_count = 0,
                              .top_index = 0,
                              .sel_index = 0,
                              .focused = false,
                              .border_attr = XTUI_ATTR(XTUI_COL_CYAN, XTUI_COL_BLACK),
                              .focus_attr = XTUI_ATTR(XTUI_COL_YELLOW, XTUI_COL_BLACK),
                              .item_attr = XTUI_ATTR(XTUI_COL_SILVER, XTUI_COL_BLACK),
                              .sel_attr = XTUI_ATTR(XTUI_COL_BLACK, XTUI_COL_GREEN),
                              .get_row = right_row_cb,
                              .user = NULL};

    load_dir_pane(&left_pane);
    load_dir_pane(&right_pane);
    left_list.item_count = left_pane.count;
    right_list.item_count = right_pane.count;

    while (true) {
        static char left_title[72], right_title[72];
        snprintf(left_title, sizeof(left_title), "%d:%s", left_pane.part, left_pane.path);
        snprintf(right_title, sizeof(right_title), "%d:%s", right_pane.part, right_pane.path);

        bool right_is_dir = (view_mode == VIEW_DIR);
        left_list.title = left_title;
        right_list.title = (view_mode == VIEW_DIR)      ? right_title
                           : (view_mode == VIEW_REMOTE) ? remote_cwd
                                                        : active_file;

        const char *mode_tag = (view_mode == VIEW_DIR)      ? "DIR"
                               : (view_mode == VIEW_REMOTE) ? "RMT"
                               : (view_mode == VIEW_HEX)    ? "HEX"
                               : (view_mode == VIEW_INFO)   ? "INF"
                               : (view_is_scr)              ? "SCR"
                               : (view_is_md)               ? "MD "
                                                            : "TXT";

        draw_menu_bar(cols);
        draw_status_bar(cols, rows, right_is_dir, mode_tag);

        xtui_list_draw(&left_list);
        xtui_list_draw(&right_list);
        xtui_refresh();

        xtui_event_t ev;
        while (!xtui_poll_event(&ev)) {
            mcBusywait(2000);
        }
        if (ev.type == EV_MOUSE_MOVE) {
            xtui_refresh();
            continue;
        }

        bool act_on_right = (right_list.focused && right_is_dir);
        dir_pane_t *src_dp = act_on_right ? &right_pane : &left_pane;
        dir_pane_t *dst_dp = act_on_right ? &left_pane : &right_pane;
        xtui_list_t *src_ls = act_on_right ? &right_list : &left_list;
        xtui_list_t *dst_ls = act_on_right ? &left_list : &right_list;
        int prev_sel = src_ls->sel_index;

        if (ev.type == EV_KEY_ESC || (ev.type == EV_KEY_CHAR && (ev.ch == 'q' || ev.ch == 'Q'))) {
            if (xtui_confirm_box("Exit xtui", "Return to shell / boot menu?", "")) {
                break;
            }
        } else if (ev.type == EV_KEY_TAB) {
            left_list.focused = !left_list.focused;
            right_list.focused = !right_list.focused;
        } else if (ev.type == EV_MOUSE_CLICK) {
            if (ev.col < left_w) {
                left_list.focused = true;
                right_list.focused = false;
            } else {
                left_list.focused = false;
                right_list.focused = true;
            }
        } else if (right_list.focused && !right_is_dir && view_mode != VIEW_HEX &&
                   (ev.type == EV_KEY_LEFT || ev.type == EV_KEY_RIGHT)) {
            if (ev.type == EV_KEY_LEFT) {
                view_hscroll = (view_hscroll >= 4) ? (view_hscroll - 4) : 0;
            } else if (view_hscroll < 208) {
                view_hscroll += 4;
            }
        } else if (ev.type == EV_KEY_CHAR && ev.ch >= '1' && ev.ch <= '4') {
            if (view_mode == VIEW_REMOTE && right_list.focused) {
                xtui_message_box("SD Partition", "Switch to left SD pane first", "to select partition 1..4.");
            } else {
                int target_part = ev.ch - '1';
                const sd_part_info_t *pi = sd_part_get_info(target_part);
                if (!pi || !pi->valid) {
                    char msg[48];
                    snprintf(msg, sizeof(msg), "Partition %d not present on SD.", target_part);
                    xtui_message_box("SD Partition", msg, "");
                } else {
                    src_dp->part = target_part;
                    strcpy(src_dp->path, "/");
                    load_dir_pane(src_dp);
                    src_ls->item_count = src_dp->count;
                    src_ls->top_index = 0;
                    src_ls->sel_index = 0;
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'v' || ev.ch == 'V')) {
            if (view_mode == VIEW_REMOTE) {
                if (right_list.sel_index < remote_count && !remote_files[right_list.sel_index].is_dir) {
                    const xtui_remote_entry_t *re = &remote_files[right_list.sel_index];
                    int got = xtui_kermit_remote_type(re->name, view_buf, VIEW_BUF_SIZE - 1);
                    if (got >= 0) {
                        view_len = (uint32_t)got;
                        snprintf(active_file, sizeof(active_file), "HOST:%s", re->name);
                        view_mode = VIEW_TXT;
                        rebuild_view_lines(rght_w);
                        right_list.item_count = view_row_count;
                        right_list.top_index = 0;
                        right_list.sel_index = 0;
                    } else {
                        xtui_message_box("Remote View Error", "Cannot stream remote file:", re->name);
                    }
                }
            } else if (remote_connected) {
                view_mode = VIEW_REMOTE;
                right_list.item_count = remote_count;
                right_list.top_index = 0;
                right_list.sel_index = 0;
            } else if (view_mode == VIEW_DIR) {
                view_mode = VIEW_TXT;
                rebuild_view_lines(rght_w);
                right_list.item_count = view_row_count;
                right_list.top_index = 0;
                right_list.sel_index = 0;
            } else {
                view_mode = VIEW_DIR;
                load_dir_pane(&right_pane);
                right_list.item_count = right_pane.count;
                right_list.top_index = 0;
                right_list.sel_index = 0;
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'h' || ev.ch == 'H')) {
            if (view_mode == VIEW_HEX) {
                view_mode = VIEW_TXT;
                rebuild_view_lines(rght_w);
            } else {
                view_mode = VIEW_HEX;
                if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                    const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                    char path[160];
                    build_child_path(path, sizeof(path), src_dp->path, sel->name);
                    open_file_preview(src_dp->part, path, sel, rght_w);
                } else {
                    rebuild_view_lines(rght_w);
                }
            }
            right_list.item_count = view_row_count;
            right_list.top_index = 0;
            right_list.sel_index = 0;
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'i' || ev.ch == 'I')) {
            if (view_mode == VIEW_INFO) {
                view_mode = VIEW_DIR;
                load_dir_pane(&right_pane);
                right_list.item_count = right_pane.count;
            } else {
                view_mode = VIEW_INFO;
                populate_file_info(src_dp->path,
                                   (src_ls->sel_index < src_dp->count) ? &src_dp->files[src_ls->sel_index] : NULL);
                right_list.item_count = view_row_count;
            }
            right_list.top_index = 0;
            right_list.sel_index = 0;
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'o' || ev.ch == 'O')) {
            if (view_mode == VIEW_REMOTE || remote_connected) {
                xtui_kermit_remote_finish();
                if (xtui_kermit_get_transport() == XTUI_KERMIT_XPORT_TCP) {
                    xtui_kermit_tcp_close();
                }
                remote_connected = false;
                view_mode = VIEW_DIR;
                load_dir_pane(&right_pane);
                right_list.item_count = right_pane.count;
                right_list.top_index = 0;
                right_list.sel_index = 0;
            } else {
                char host_buf[32];
                strncpy(host_buf, remote_host_addr, sizeof(host_buf) - 1);
                host_buf[sizeof(host_buf) - 1] = '\0';
                if (xtui_input_box("Kermit Remote Host", "IP:port (blank=Serial):", host_buf, sizeof(host_buf))) {
                    bool xport_ok = true;
                    if (host_buf[0] != '\0') {
                        if (xtui_kermit_tcp_connect(host_buf)) {
                            if (strcmp(remote_host_addr, host_buf) != 0) {
                                strncpy(remote_host_addr, host_buf, sizeof(remote_host_addr) - 1);
                                remote_host_addr[sizeof(remote_host_addr) - 1] = '\0';
                                save_xtui_cfg();
                            }
                        } else {
                            xtui_message_box("TCP Connect Error", "Cannot connect W5500 to:", host_buf);
                            xport_ok = false;
                        }
                    } else {
                        xtui_kermit_set_transport(XTUI_KERMIT_XPORT_SERIAL);
                    }

                    if (xport_ok) {
                        char pwd[120];
                        if (xtui_kermit_remote_cwd(".", pwd, sizeof(pwd))) {
                            set_remote_title_from_pwd(pwd);
                            mcBusywait(150000);
                        }
                        int cnt = xtui_kermit_remote_dir(remote_files, 128);
                        if (cnt > 0) {
                            remote_connected = true;
                            remote_count = cnt;
                            view_mode = VIEW_REMOTE;
                            right_list.item_count = remote_count;
                            right_list.top_index = 0;
                            right_list.sel_index = 0;
                            left_list.focused = false;
                            right_list.focused = true;
                        } else {
                            if (xtui_kermit_get_transport() == XTUI_KERMIT_XPORT_TCP) {
                                xtui_kermit_tcp_close();
                            }
                            xtui_message_box("Remote Connect Error", "No directory response from", "C-Kermit server.");
                        }
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'p' || ev.ch == 'P')) {
            if (!remote_connected && view_mode != VIEW_REMOTE) {
                xtui_message_box("Remote Print", "Connect to Kermit server", "([O]nl) first to print.");
            } else if (view_mode == VIEW_REMOTE && right_list.focused) {
                if (right_list.sel_index < remote_count && !remote_files[right_list.sel_index].is_dir) {
                    const xtui_remote_entry_t *re = &remote_files[right_list.sel_index];
                    if (xtui_confirm_box("Remote Print", "Spool remote file to printer?", re->name)) {
                        if (xtui_kermit_remote_print(re->name)) {
                            xtui_message_box("Remote Print OK", "Sent print request:", re->name);
                        } else {
                            xtui_message_box("Remote Print Error", "Host printer rejected:", re->name);
                        }
                    }
                }
            } else if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                if (xtui_confirm_box("Print Local SD File", "Upload & spool to host printer?", sel->name)) {
                    char path[160];
                    build_child_path(path, sizeof(path), src_dp->path, sel->name);
                    ensure_pane_part(src_dp->part);
                    if (xtui_kermit_send(path, sel->name, sel->cluster, sel->size)) {
                        mcBusywait(150000);
                        if (xtui_kermit_remote_print(sel->name)) {
                            xtui_message_box("Print OK", "Uploaded & spooled:", sel->name);
                        } else {
                            xtui_message_box("Print Error", "Uploaded, but lpr failed:", sel->name);
                        }
                        if (view_mode == VIEW_REMOTE) {
                            mcBusywait(150000);
                            int cnt = xtui_kermit_remote_dir(remote_files, 128);
                            if (cnt > 0) {
                                remote_count = cnt;
                                right_list.item_count = remote_count;
                            }
                        }
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'c' || ev.ch == 'C' || ev.ch == 'm' || ev.ch == 'M')) {
            bool is_move = (ev.ch == 'm' || ev.ch == 'M');
            if (view_mode == VIEW_REMOTE && !is_move) {
                if (right_list.focused) {
                    if (right_list.sel_index < remote_count && !remote_files[right_list.sel_index].is_dir) {
                        ensure_pane_part(left_pane.part);
                        if (xtui_kermit_remote_get(remote_files[right_list.sel_index].name, left_pane.path)) {
                            load_dir_pane(&left_pane);
                            left_list.item_count = left_pane.count;
                        }
                    }
                } else if (left_list.sel_index < left_pane.count && !left_pane.files[left_list.sel_index].is_dir) {
                    const dir_entry_t *sel = &left_pane.files[left_list.sel_index];
                    char path[160];
                    ensure_pane_part(left_pane.part);
                    build_child_path(path, sizeof(path), left_pane.path, sel->name);
                    if (xtui_kermit_send(path, sel->name, sel->cluster, sel->size)) {
                        mcBusywait(150000);
                        int cnt = xtui_kermit_remote_dir(remote_files, 128);
                        if (cnt > 0) {
                            remote_count = cnt;
                            right_list.item_count = remote_count;
                        }
                    }
                }
            } else if (view_mode != VIEW_DIR) {
                xtui_message_box(is_move ? "Move File" : "Copy File", "Press [V] first to open",
                                 "destination folder on right.");
            } else if (src_dp->part == dst_dp->part && strcmp(src_dp->path, dst_dp->path) == 0) {
                xtui_message_box(is_move ? "Move File" : "Copy File", "Source and destination",
                                 "directories are the same!");
            } else if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                char src_path[160], dst_path[160];
                build_child_path(src_path, sizeof(src_path), src_dp->path, sel->name);
                build_child_path(dst_path, sizeof(dst_path), dst_dp->path, sel->name);

                bool ok_go = true;
                ensure_pane_part(dst_dp->part);
                if (sd_file_exists(dst_path)) {
                    ok_go = xtui_confirm_box("Overwrite File?", "Destination already exists:", dst_path);
                }
                if (ok_go) {
                    uint32_t written = 0;
                    if (copy_sd_file(src_dp->part, src_path, sel, dst_dp->part, dst_path, &written)) {
                        if (is_move) {
                            ensure_pane_part(src_dp->part);
                            if (written == sel->size) {
                                int rc = fl_remove(src_path);
                                if (rc != 0 && src_path[0] == '/') rc = fl_remove(src_path + 1);
                                if (rc != 0)
                                    xtui_message_box("Move Warning", "Copied, but could not remove:", src_path);
                            } else {
                                xtui_message_box("Move Warning", "Size mismatch; kept source:", src_path);
                            }
                        }
                        load_dir_pane(&left_pane);
                        load_dir_pane(&right_pane);
                        left_list.item_count = left_pane.count;
                        right_list.item_count = right_pane.count;
                    } else {
                        xtui_message_box(is_move ? "Move Error" : "Copy Error", "Failed writing:", dst_path);
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'd' || ev.ch == 'D')) {
            if (view_mode == VIEW_REMOTE && right_list.focused) {
                if (right_list.sel_index < remote_count) {
                    const xtui_remote_entry_t *re = &remote_files[right_list.sel_index];
                    if (strcmp(re->name, "..") != 0) {
                        if (re->is_dir) {
                            xtui_message_box("Remote Delete", "Remote directory removal", "is not supported.");
                        } else if (xtui_confirm_box("Remote Delete", "Permanently delete on host?", re->name)) {
                            if (xtui_kermit_remote_del(re->name)) {
                                mcBusywait(150000);
                                int cnt = xtui_kermit_remote_dir(remote_files, 128);
                                if (cnt > 0) {
                                    remote_count = cnt;
                                    right_list.item_count = remote_count;
                                    if (right_list.sel_index >= remote_count) {
                                        right_list.sel_index = remote_count - 1;
                                    }
                                }
                            } else {
                                xtui_message_box("Remote Delete Error", "Server refused delete:", re->name);
                            }
                        }
                    }
                }
            } else if (src_ls->sel_index < src_dp->count) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                if (strcmp(sel->name, "..") != 0) {
                    if (sel->is_dir) {
                        xtui_message_box("Delete Folder", "Directory removal is not", "supported by libsdfat.");
                    } else {
                        char target[160];
                        build_child_path(target, sizeof(target), src_dp->path, sel->name);
                        if (xtui_confirm_box("Confirm Delete", "Permanently delete file?", target)) {
                            ensure_pane_part(src_dp->part);
                            int rc = fl_remove(target);
                            if (rc != 0 && target[0] == '/') rc = fl_remove(target + 1);
                            if (rc == 0) {
                                load_dir_pane(src_dp);
                                src_ls->item_count = src_dp->count;
                                if (view_mode == VIEW_DIR && strcmp(src_dp->path, dst_dp->path) == 0) {
                                    load_dir_pane(dst_dp);
                                    dst_ls->item_count = dst_dp->count;
                                }
                            } else {
                                xtui_message_box("Delete Error", "Failed to delete file:", target);
                            }
                        }
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'r' || ev.ch == 'R')) {
            if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                char new_name[64];
                strncpy(new_name, sel->name, sizeof(new_name) - 1);
                new_name[sizeof(new_name) - 1] = '\0';

                if (xtui_input_box("Rename File", "Enter new filename:", new_name, sizeof(new_name)) &&
                    strcmp(new_name, sel->name) != 0) {
                    char old_path[160], new_path[160];
                    build_child_path(old_path, sizeof(old_path), src_dp->path, sel->name);
                    build_child_path(new_path, sizeof(new_path), src_dp->path, new_name);
                    ensure_pane_part(src_dp->part);
                    if (sd_file_exists(new_path)) {
                        xtui_message_box("Rename Error", "Target already exists:", new_path);
                    } else {
                        uint32_t written = 0;
                        ensure_pane_part(src_dp->part);
                        if (copy_sd_file(src_dp->part, old_path, sel, src_dp->part, new_path, &written) &&
                            written == sel->size) {
                            fl_remove(old_path[0] == '/' ? old_path + 1 : old_path);
                            load_dir_pane(src_dp);
                            src_ls->item_count = src_dp->count;
                            if (view_mode == VIEW_DIR && strcmp(src_dp->path, dst_dp->path) == 0) {
                                load_dir_pane(dst_dp);
                                dst_ls->item_count = dst_dp->count;
                            }
                        } else {
                            xtui_message_box("Rename Error", "Failed renaming to:", new_path);
                        }
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'k' || ev.ch == 'K')) {
            char dir_name[64] = "";
            if (xtui_input_box("Create Directory", "New folder name:", dir_name, sizeof(dir_name))) {
                char new_dir[160];
                build_child_path(new_dir, sizeof(new_dir), src_dp->path, dir_name);
                ensure_pane_part(src_dp->part);
                if (fl_createdirectory(new_dir) || (new_dir[0] == '/' && fl_createdirectory(new_dir + 1))) {
                    load_dir_pane(src_dp);
                    src_ls->item_count = src_dp->count;
                    if (view_mode == VIEW_DIR && strcmp(src_dp->path, dst_dp->path) == 0) {
                        load_dir_pane(dst_dp);
                        dst_ls->item_count = dst_dp->count;
                    }
                } else {
                    xtui_message_box("MkDir Error", "Could not create folder:", new_dir);
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'n' || ev.ch == 'N')) {
            char file_name[64] = "";
            if (xtui_input_box("Create Empty File", "New filename:", file_name, sizeof(file_name))) {
                char new_file[160];
                build_child_path(new_file, sizeof(new_file), src_dp->path, file_name);
                ensure_pane_part(src_dp->part);
                if (sd_file_exists(new_file)) {
                    xtui_message_box("New File Error", "File already exists:", new_file);
                } else {
                    FILE *fn = open_sd_file(new_file, "wb");
                    if (fn) {
                        fl_fclose(fn);
                        load_dir_pane(src_dp);
                        for (int idx = 0; idx < src_dp->count; idx++) {
                            if (strcmp(src_dp->files[idx].name, file_name) == 0) {
                                src_ls->sel_index = idx;
                                break;
                            }
                        }
                        src_ls->item_count = src_dp->count;
                        if (view_mode == VIEW_DIR && strcmp(src_dp->path, dst_dp->path) == 0) {
                            load_dir_pane(dst_dp);
                            dst_ls->item_count = dst_dp->count;
                        }
                    } else {
                        xtui_message_box("New File Error", "Could not create file:", new_file);
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'e' || ev.ch == 'E')) {
            if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                if (has_ext_ci(sel->name, "BIN") || has_ext_ci(sel->name, "XRA")) {
                    xtui_message_box("Edit File", "Binary/image file cannot be", "opened in text editor.");
                } else {
                    char path[160];
                    build_child_path(path, sizeof(path), src_dp->path, sel->name);
                    bool is_scr = has_ext_ci(sel->name, "SCR");
                    uint16_t scr_num = 1U;
                    bool proceed = true;

                    if (is_scr) {
                        char num_buf[16] = "1";
                        if (view_mode == VIEW_TXT && view_is_scr && strcmp(active_file, path) == 0 &&
                            right_list.sel_index >= 17) {
                            snprintf(num_buf, sizeof(num_buf), "%d", right_list.sel_index / 17);
                        }
                        if (xtui_input_box("FORTH Screen Editor", "Screen number (1+):", num_buf, sizeof(num_buf))) {
                            int v = 0;
                            for (size_t k = 0; num_buf[k] >= '0' && num_buf[k] <= '9'; k++) {
                                v = v * 10 + (num_buf[k] - '0');
                            }
                            scr_num = (uint16_t)v;
                        } else {
                            proceed = false;
                        }
                    }

                    if (proceed) {
                        bool was_60 = (xtui_rows() == 60);
                        ensure_pane_part(src_dp->part);
                        xtui_shutdown();
                        if (is_scr) {
                            forth_screen_editor_file(path, scr_num);
                        } else {
                            (void)xedit_text_file(path, cols, rows);
                        }
                        while (mcCheckInput()) {
                            (void)mcInputchar();
                        }
                        printf("\033c");
                        if (was_60) {
                            printf("\033)\033[2J\033[H");
                        }
                        xtui_init();
                        load_dir_pane(&left_pane);
                        load_dir_pane(&right_pane);
                        left_list.item_count = left_pane.count;
                        right_list.item_count = right_pane.count;
                        if (view_mode != VIEW_DIR) {
                            open_file_preview(src_dp->part, path, sel, rght_w);
                            right_list.item_count = view_row_count;
                        }
                    }
                }
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'g' || ev.ch == 'G')) {
            ensure_pane_part(src_dp->part);
            if (xtui_kermit_get(src_dp->path)) {
                load_dir_pane(&left_pane);
                load_dir_pane(&right_pane);
                left_list.item_count = left_pane.count;
                right_list.item_count = right_pane.count;
            }
        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 's' || ev.ch == 'S')) {
            if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                char path[160];
                build_child_path(path, sizeof(path), src_dp->path, sel->name);
                ensure_pane_part(src_dp->part);
                (void)xtui_kermit_send(path, sel->name, sel->cluster, sel->size);
            }

        } else if (ev.type == EV_KEY_CHAR && ev.ch == '!') {
            xtui_rom_mon_shell();
            load_dir_pane(&left_pane);
            load_dir_pane(&right_pane);
            left_list.item_count = left_pane.count;
            if (view_mode == VIEW_DIR) right_list.item_count = right_pane.count;

        } else if (ev.type == EV_KEY_CHAR && (ev.ch == 'x' || ev.ch == 'X')) {
            if (src_ls->sel_index < src_dp->count && !src_dp->files[src_ls->sel_index].is_dir) {
                const dir_entry_t *sel = &src_dp->files[src_ls->sel_index];
                if (!has_ext_ci(sel->name, "BIN")) {
                    xtui_message_box("Run Binary", "Not a .BIN executable:", sel->name);
                } else {
                    char path[160];
                    build_child_path(path, sizeof(path), src_dp->path, sel->name);
                    char args_buf[128] = "";
                    if (xtui_input_box("Run Binary", "Arguments (blank for none):", args_buf, sizeof(args_buf))) {
                        run_sd_binary(src_dp->part, path, sel, args_buf);
                        load_dir_pane(&left_pane);
                        load_dir_pane(&right_pane);
                        left_list.item_count = left_pane.count;
                        if (view_mode == VIEW_DIR) right_list.item_count = right_pane.count;
                        continue;
                    }
                }
            }
        }
        bool activated = false;
        xtui_list_t *active_ls = left_list.focused ? &left_list : &right_list;
        xtui_list_handle_event(active_ls, &ev, &activated);

        if (view_mode == VIEW_INFO && left_list.focused && left_list.sel_index != prev_sel &&
            left_list.sel_index < left_pane.count) {
            populate_file_info(left_pane.path, &left_pane.files[left_list.sel_index]);
            right_list.item_count = view_row_count;
            right_list.top_index = 0;
            right_list.sel_index = 0;
        }
        if (activated && right_list.focused && view_mode == VIEW_REMOTE) {
            if (right_list.sel_index < remote_count) {
                const xtui_remote_entry_t *re = &remote_files[right_list.sel_index];
                if (re->is_dir) {
                    char pwd[120];
                    if (xtui_kermit_remote_cwd(re->name, pwd, sizeof(pwd))) {
                        set_remote_title_from_pwd(pwd);
                        mcBusywait(150000);
                        int cnt = xtui_kermit_remote_dir(remote_files, 128);
                        if (cnt > 0) {
                            remote_count = cnt;
                            right_list.item_count = remote_count;
                            right_list.top_index = 0;
                            right_list.sel_index = 0;
                        }
                    }
                } else {
                    ensure_pane_part(left_pane.part);
                    if (xtui_kermit_remote_get(re->name, left_pane.path)) {
                        load_dir_pane(&left_pane);
                        left_list.item_count = left_pane.count;
                    }
                }
            }
        } else if (activated && (left_list.focused || view_mode == VIEW_DIR)) {
            dir_pane_t *dp = left_list.focused ? &left_pane : &right_pane;
            xtui_list_t *lst = left_list.focused ? &left_list : &right_list;
            if (lst->sel_index < dp->count) {
                const dir_entry_t *sel = &dp->files[lst->sel_index];
                if (sel->is_dir) {
                    navigate_dir(dp, lst, sel->name);
                    if (view_mode == VIEW_INFO && left_list.focused && dp->count > 0) {
                        populate_file_info(dp->path, &dp->files[0]);
                        right_list.item_count = view_row_count;
                    }
                } else {
                    char path[160];
                    build_child_path(path, sizeof(path), dp->path, sel->name);

                    if (view_mode == VIEW_HEX) {
                        open_file_preview(dp->part, path, sel, rght_w);
                        right_list.item_count = view_row_count;
                        right_list.top_index = 0;
                        right_list.sel_index = 0;
                    } else if (has_ext_ci(sel->name, "BIN")) {
                        run_sd_binary(dp->part, path, sel, "");
                        load_dir_pane(&left_pane);
                        load_dir_pane(&right_pane);
                        left_list.item_count = left_pane.count;
                        if (view_mode == VIEW_DIR) right_list.item_count = right_pane.count;
                    } else if (has_ext_ci(sel->name, "XRA")) {
                        ensure_pane_part(dp->part);
                        xra_view_status_t st = xra_view_file(path);
                        if (st == XRA_VIEW_ERR_OPEN) {
                            xtui_message_box("XRA Viewer", "Cannot open image:", path);
                        } else if (st == XRA_VIEW_ERR_HEADER) {
                            xtui_message_box("XRA Viewer", "Invalid XRAW image header:", path);
                        } else if (st == XRA_VIEW_ERR_MODE) {
                            xtui_message_box("XRA Viewer", "Xosera mode init failed:", path);
                        } else {
                            xtui_init();
                        }
                    } else {
                        open_file_preview(dp->part, path, sel, rght_w);
                        right_list.item_count = view_row_count;
                        right_list.top_index = 0;
                        right_list.sel_index = 0;
                    }
                }
            }
        }
    }

    xtui_shutdown();
}
