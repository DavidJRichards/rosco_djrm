#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <machine.h>
#include <sst_flash.h>
#include <sdfat.h>

#define ROM_BASE         0x00E00000UL
#define EROM_BASE        (ROM_BASE)
#define OROM_BASE        (ROM_BASE + 1UL)
#define TARGET_OFFSET    0x00050000UL  /* 0x00E50000 */
#define START_SECTOR     (TARGET_OFFSET / (SST_SECT_SIZE * 2UL)) /* Sector 40 */
#define MAX_IMAGE_SIZE   0x00020000UL  /* 128 KB (Sectors 40..55) */

extern char _end[];

static bool write_memmon_rom(const uint8_t *cbuf, uint32_t size) {
    uint8_t next_sector = (uint8_t)START_SECTOR;
    uint32_t half_size = (size + 1UL) / 2UL;
    uint32_t half_base = TARGET_OFFSET / 2UL;

    for (uint32_t i = 0; i < half_size; i++) {
        if ((i % SST_SECT_SIZE) == 0) {
            if (!sst_sector_erase(EROM_BASE, next_sector)) return false;
            if (!sst_sector_erase(OROM_BASE, next_sector)) return false;
            next_sector++;
        }
        if (!sst_write_byte(EROM_BASE, half_base + i, cbuf[i << 1])) return false;
        if (!sst_write_byte(OROM_BASE, half_base + i, cbuf[(i << 1) | 1])) return false;
    }
    return true;
}

int kmain(void) {
    SSTDeviceId even, odd;
    uint8_t *buffer = (uint8_t *)&_end;

    printf("\nrosco_m68k Memmon ROM Flasher (Target: 0x00E50000)\n");
    printf("==================================================\n\n");

    uint8_t intr_mask = mcDisableInterrupts();
    sst_get_device_info(EROM_BASE, &even);
    sst_get_device_info(OROM_BASE, &odd);
    mcEnableInterrupts(intr_mask);

    printf("EVEN ROM: %s (%s)\n", sst_get_device_name(&even), sst_get_manufacturer_name(&even));
    printf("ODD  ROM: %s (%s)\n", sst_get_device_name(&odd),  sst_get_manufacturer_name(&odd));

    if (even.manufacturer != SST_MFR_SST || odd.manufacturer != SST_MFR_SST) {
        printf("ERROR: SST flash not detected (check JP3 write-enable jumper).\n");
        return 1;
    }

    if (!SD_check_support() || !SD_FAT_initialize()) {
        printf("ERROR: SD card initialization failed.\n");
        return 1;
    }

    FL_FILE *f = fl_fopen("/MEMMON_R.BIN", "r");
    if (!f) {
        printf("ERROR: /MEMMON_R.BIN not found on SD card.\n");
        return 1;
    }

    fl_fseek(f, 0L, SEEK_END);
    uint32_t sz = (uint32_t)fl_ftell(f);
    fl_fseek(f, 0L, SEEK_SET);

    if (sz == 0 || sz > MAX_IMAGE_SIZE) {
        printf("ERROR: Invalid /MEMMON_R.BIN size (%lu bytes; max 131072).\n", (unsigned long)sz);
        fl_fclose(f);
        return 1;
    }
    if (sz & 1UL) sz++; /* Pad to even byte count */

    if (fl_fread(buffer, 1, (int)sz, f) != (int)sz) {
        printf("ERROR: Failed reading /MEMMON_R.BIN.\n");
        fl_fclose(f);
        return 1;
    }
    fl_fclose(f);

    printf("Loaded /MEMMON_R.BIN (%lu bytes). Press 'Y' to flash 0x00E50000: ", (unsigned long)sz);
    char c = mcReadchar();
    printf("%c\n", c);
    if (c != 'Y' && c != 'y') {
        printf("Aborted.\n");
        return 0;
    }

    printf("Flashing 0x00E50000 (sectors %u..%u) - DO NOT POWER OFF...\n",
           (unsigned)START_SECTOR, (unsigned)(START_SECTOR + ((sz + 8191UL) / 8192UL) - 1));

    intr_mask = mcDisableInterrupts();
    bool ok = write_memmon_rom(buffer, sz);
    mcEnableInterrupts(intr_mask);

    if (!ok) {
        printf("ERROR: Flash write failed!\n");
        return 1;
    }

    /* Verify written bytes against buffer */
    const volatile uint8_t *rom = (const volatile uint8_t *)0x00E50000UL;
    for (uint32_t i = 0; i < sz; i++) {
        if (rom[i] != buffer[i]) {
            printf("ERROR: Verify mismatch at 0x%08lX (got 0x%02X, expected 0x%02X)\n",
                   (unsigned long)(0x00E50000UL + i), rom[i], buffer[i]);
            return 1;
        }
    }

    printf("SUCCESS! Verified %lu bytes at 0x00E50000.\n", (unsigned long)sz);
    return 0;
}
