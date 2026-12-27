#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <sdfat.h>
#include <machine.h>
#include "xosera_m68k_api.h"

#define MAX_FILES    128
#define MAX_NAME_LEN 64

typedef struct {
    char     magic[4];   // "XRAW"
    uint16_t width;      // 320 or 424
    uint16_t height;     // 240
    uint8_t  reserved[8];
} xraw_header_t;

static uint16_t palette_buf[256];
static uint16_t chunk_buf[4096]; // 8 KB buffer for fast SD card reads
static char     file_list[MAX_FILES][MAX_NAME_LEN];

static const uint16_t ansi_colors[16] = {
    0x0000, 0x000a, 0x00a0, 0x00aa, 0x0a00, 0x0a0a, 0x0aa0, 0x0aaa,
    0x0555, 0x055f, 0x05f5, 0x05ff, 0x0f55, 0x0f5f, 0x0ff5, 0x0fff
};

static bool has_raw_extension(const char *name) {
    size_t len = strlen(name);
    if (len < 5) return false;
    return (name[len - 4] == '.' &&
            toupper((unsigned char)name[len - 3]) == 'X' &&
            toupper((unsigned char)name[len - 2]) == 'R' &&
            toupper((unsigned char)name[len - 1]) == 'A');
}

static int scan_raw_files(void) {
    static FL_DIR dirstat;
    static struct fs_dir_ent dirent;
    int count = 0;

    if (fl_opendir("/", &dirstat)) {
        while (fl_readdir(&dirstat, &dirent) == 0 && count < MAX_FILES) {
            if (!dirent.is_dir && has_raw_extension(dirent.filename)) {
                snprintf(file_list[count], MAX_NAME_LEN, "%s", dirent.filename);
                count++;
            }
        }
        fl_closedir(&dirstat);
    }
    return count;
}

static void restore_text_console(uint16_t orig_width, uint16_t orig_tile_ctrl) {
//static void restore_text_console(uint16_t orig_width) {
    xv_prep();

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

    // Restore Playfield A to 1-bpp 8x16 text mode (80x30 or 106x30)
    xreg_setw(PA_GFX_CTRL, 0x0000);
    xreg_setw(PA_TILE_CTRL, 0x000F);
    xreg_setw(PA_DISP_ADDR, 0x0000);
    xreg_setw(PA_LINE_LEN, xosera_vid_width() / 8);
    xreg_setw(PA_HV_FSCALE, 0x0000);
    xreg_setw(PA_H_SCROLL, 0x0000);
    xreg_setw(PA_V_SCROLL, 0x0000);

    // Blank Playfield B
    xreg_setw(PB_GFX_CTRL, 0x0080);

    // Restore standard 16-color ANSI palette
    xmem_setw_next_addr(XR_COLOR_A_ADDR);
    for (uint16_t i = 0; i < 16; i++) {
        xmem_setw_next(ansi_colors[i]);
    }

    while (mcCheckchar()) {
        mcReadchar();
    }
	printf("\033c");
	if ((orig_tile_ctrl & 0x000F) == 0x0007) {
		printf("\033)\033[2J\033[H"); /* Restore 8x8 60-row firmware terminal state */
	}
}

static void display_raw_file(const char *filename, uint16_t orig_width, uint16_t orig_tile_ctrl) {
//static void display_raw_file(const char *filename, uint16_t orig_width) {
    xv_prep();

    char path_buf[MAX_NAME_LEN + 4];
    snprintf(path_buf, sizeof(path_buf), "/%s", filename);

    FILE *f = fl_fopen(path_buf, "rb");
    if (!f) {
        printf("Error: Cannot open %s\r\n", path_buf);
        mcReadchar();
        return;
    }

    xraw_header_t hdr;
    if (fl_fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        hdr.magic[0] != 'X' || hdr.magic[1] != 'R' ||
        hdr.magic[2] != 'A' || hdr.magic[3] != 'W') {
        printf("Error: Invalid XRAW header in %s\r\n", path_buf);
        fl_fclose(f);
        mcReadchar();
        return;
    }

    if ((hdr.width != 320 && hdr.width != 424) || hdr.height != 240) {
        printf("Error: Unsupported size %ux%u in %s\r\n", hdr.width, hdr.height, path_buf);
        fl_fclose(f);
        mcReadchar();
        return;
    }

    fl_fread(palette_buf, 1, 512, f);

    uint16_t target_w = (hdr.width == 424) ? 848 : 640;
    if (xosera_vid_width() != target_w) {
        uint8_t cfg = (hdr.width == 424) ? XINIT_CONFIG_848x480 : XINIT_CONFIG_640x480;
        if (!xosera_init(cfg)) {
            fl_fclose(f);
            printf("Error: Xosera init failed.\r\n");
            mcReadchar();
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
        xmem_setw_next(palette_buf[i]);
    }

    xm_setbl(SYS_CTRL, 0x0F);
    uint32_t bytes_remaining = (uint32_t)hdr.width * hdr.height;
    xm_setw(WR_INCR, 0x0001);
    xm_setw(WR_ADDR, 0x0000);
    while (bytes_remaining > 0) {
        size_t to_read = (bytes_remaining > 8192) ? 8192 : bytes_remaining;
        size_t bytes_got = fl_fread(chunk_buf, 1, to_read, f);
        if (bytes_got == 0) break;
        size_t words_got = bytes_got >> 1;
        for (size_t i = 0; i < words_got; i++) {
            xm_setw(DATA, chunk_buf[i]);
        }
        bytes_remaining -= bytes_got;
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

    mcReadchar();    
    restore_text_console(orig_width, orig_tile_ctrl);
//    restore_text_console(orig_width);
}

static int xview_media_read(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    SDCard *card = SD_FAT_get_sd_card();
    if (!card) return 0;
    for (uint32_t i = 0; i < sector_count; i++) {
        if (!SD_read_block(card, sector + i, buffer + (i * 512U))) return 0;
    }
    return 1;
}

int kmain(void) {
    xv_prep();

    if (!SD_check_support()) {
        printf("Error: SD card not supported.\r\n");
        _WARM_BOOT();
        return 1;
    }

    bool mounted = false;
    if (SD_FAT_get_sd_card() != NULL) {
        mounted = (fl_attach_media(xview_media_read, NULL) == FAT_INIT_OK);
    }
    if (!mounted) {
        mounted = SD_FAT_initialize();
    }
    if (!mounted) {
        printf("Error: SD card init failed.\r\n");
        _WARM_BOOT();
        return 1;
    }

    uint16_t orig_width     = xosera_vid_width();
    uint16_t orig_tile_ctrl = xreg_getw(PA_TILE_CTRL);
    int file_count = scan_raw_files();

    if (file_count == 0) {
        printf("No .XRA files found in root directory.\r\nPress any key to exit...\r\n");
        mcReadchar();
        return 0;
    }

    // Use 3 columns in 106-col widescreen (34 chars/col), or 2 columns in 80-col mode (38 chars/col)
    int cols = (xosera_vid_width() >= 848) ? 3 : 2;
    int col_name_width = (cols == 3) ? 26 : 30;
    int rows_per_page = 22;
    int per_page = cols * rows_per_page;
    int total_pages = (file_count + per_page - 1) / per_page;
    int page = 0;

    while (true) {
        int start = page * per_page;
        int end = start + per_page;
        if (end > file_count) end = file_count;
        int page_items = end - start;
        int rows = (page_items + cols - 1) / cols;

        printf("\033c=== Xosera Raw Image Viewer (Page %d/%d, %d files) ===\r\n\r\n",
               page + 1, total_pages, file_count);

        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = start + (c * rows) + r;
                if (idx < end) {
                    printf(" [%3d] %-*.*s ", idx + 1, col_name_width, col_name_width, file_list[idx]);
                }
            }
            printf("\r\n");
        }

        printf("\r\nSelect [1-%d] (Enter=%d", file_count, start + 1);
        if (total_pages > 1) {
            printf(", N=Next, P=Prev");
        }
        printf(", 0/Q=Exit): ");

        char input[16] = {0};
        int len = 0;
        while (len < (int)sizeof(input) - 1) {
            char c = mcReadchar();
            if (c == '\r' || c == '\n') {
                printf("\r\n");
                break;
            } else if ((c == '\b' || c == 0x7F) && len > 0) {
                len--;
                printf("\b \b");
            } else if (c >= ' ' && c <= '~') {
                input[len++] = c;
                printf("%c", c);
            }
        }
        input[len] = '\0';

        if (input[0] == '0' || input[0] == 'q' || input[0] == 'Q') {
            break;
        }
        if ((input[0] == 'n' || input[0] == 'N') && total_pages > 1) {
            page = (page + 1) % total_pages;
            continue;
        }
        if ((input[0] == 'p' || input[0] == 'P') && total_pages > 1) {
            page = (page + total_pages - 1) % total_pages;
            continue;
        }

        // Default to first item on current page on empty Enter
        int choice = start + 1;
        if (len > 0) {
            choice = 0;
            for (int j = 0; j < len; j++) {
                if (input[j] >= '0' && input[j] <= '9') {
                    choice = (choice * 10) + (input[j] - '0');
                } else {
                    choice = -1;
                    break;
                }
            }
        }

	if (choice >= 1 && choice <= file_count) {
	    display_raw_file(file_list[choice - 1], orig_width, orig_tile_ctrl);
	}
	else {
            printf("Invalid selection. Press any key...\r\n");
            mcReadchar();
        }
    }

    restore_text_console(orig_width, orig_tile_ctrl);
    _WARM_BOOT();
    return 0;
}
