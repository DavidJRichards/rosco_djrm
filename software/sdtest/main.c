#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <machine.h>
#include <sdfat.h>

static FL_DIR dirstat;
static union {
    struct fs_dir_ent ent;
    uint8_t           pad[512];
} dirent_u;

static void list_dir(const char *path) {
    printf("Opening directory: %s\r\n", path);

    if (!fl_opendir(path, &dirstat)) {
        printf("  [FAIL] fl_opendir returned NULL\r\n");
        return;
    }

    int count = 0;
    while (fl_readdir(&dirstat, &dirent_u.ent) == 0) {
        printf("  %c %-24s %8lu\r\n",
               dirent_u.ent.is_dir ? 'D' : 'F',
               dirent_u.ent.filename,
               (unsigned long)dirent_u.ent.size);
        count++;
    }
    fl_closedir(&dirstat);

    printf("Total entries: %d\r\n", count);
}

int kmain(void) {
    printf("\r\n=== rosco_m68k Standalone SD Directory Test ===\r\n");

    if (!SD_check_support() || !SD_FAT_initialize()) {
        printf("  [FAIL] SD card init failed.\r\n");
        _WARM_BOOT();
        return 1;
    }
    printf("  [PASS] SD card initialized.\r\n");

    list_dir("/");

    printf("\r\nPress any key to exit...\r\n");
    (void)mcReadchar();
    return 0;
    _WARM_BOOT();
    return 0;
}
