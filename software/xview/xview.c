#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <sdfat.h>
#include <machine.h>
#include "xosera_m68k_api.h"
#include "xra_view.h"
#include "xtui_rom_api.h"
#include "../common/rosco_args.h"

#define MAX_FILES    128
#define MAX_NAME_LEN 64

static char     file_list[MAX_FILES][MAX_NAME_LEN];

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

static int xview_media_read(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    SDCard *card = SD_FAT_get_sd_card();
    if (!card) return 0;
    for (uint32_t i = 0; i < sector_count; i++) {
        if (!SD_read_block(card, sector + i, buffer + (i * 512U))) return 0;
    }
    return 1;
}

int kmain(void) {
        int argc = 0;
        char **argv = NULL;
        if (rosco_get_args(&argc, &argv) && argc >= 2 && argv[1][0] != '\0') {
            const xtui_rom_api_t *rom = xtui_rom_get_api();
            if (rom) (void)rom->view_xra_file(argv[1]);
            else     (void)xra_view_file(argv[1]);
            return 0;
        }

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
            char path_buf[MAX_NAME_LEN + 4];
            snprintf(path_buf, sizeof(path_buf), "/%s", file_list[choice - 1]);
            const xtui_rom_api_t *rom = xtui_rom_get_api();
            xra_view_status_t st = rom ? (xra_view_status_t)rom->view_xra_file(path_buf)
                                       : xra_view_file(path_buf);
            if (st != XRA_VIEW_OK) {
                printf("Error (%d) viewing %s. Press any key...\r\n", (int)st, path_buf);
                mcReadchar();
            }
        }
    }

    xra_restore_text_console(orig_width, orig_tile_ctrl);
    _WARM_BOOT();
    return 0;
}
