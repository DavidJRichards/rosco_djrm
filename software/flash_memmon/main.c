#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <machine.h>
#include <sst_flash.h>
#include <sdfat.h>
#include "../common/mem_map.h"
#include "../common/rosco_args.h"

#define ROM_BASE 0x00E00000UL
#define EROM_BASE (ROM_BASE)
#define OROM_BASE (ROM_BASE + 1UL)

#define BIOS_OFFSET 0x00000000UL
#define BIOS_MAX_SIZE 0x00050000UL

#define MEMMON_OFFSET 0x00050000UL
#define MEMMON_MAX_SIZE 0x00020000UL

#define XTUI_OFFSET 0x00070000UL
#define XTUI_MAX_SIZE 0x00040000UL

#define EMUTOS_OFFSET_EB 0x000B0000UL
#define EMUTOS_OFFSET_EC 0x000C0000UL

static bool write_rom_slot(uint32_t target_offset, const uint8_t *cbuf, uint32_t size) {
    uint8_t next_sector = (uint8_t)(target_offset / (SST_SECT_SIZE * 2UL));
    uint32_t half_size = (size + 1UL) / 2UL;
    uint32_t half_base = target_offset / 2UL;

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
    int argc = 0;
    char **argv = NULL;
    (void)rosco_get_args(&argc, &argv);

    printf("\r\n=== Flash Test (Stages 1..5) ===\r\n");

    /* Stage 2: SST Flash ID probe */
    SSTDeviceId even, odd;
    uint8_t intr_mask = mcDisableInterrupts();
    sst_get_device_info(EROM_BASE, &even);
    sst_get_device_info(OROM_BASE, &odd);
    mcEnableInterrupts(intr_mask);
    printf("EVEN ROM: %s (%s)\r\n", sst_get_device_name(&even), sst_get_manufacturer_name(&even));
    printf("ODD  ROM: %s (%s)\r\n\r\n", sst_get_device_name(&odd), sst_get_manufacturer_name(&odd));

    if (even.manufacturer != SST_MFR_SST || odd.manufacturer != SST_MFR_SST) {
        printf("ERROR: SST flash not detected (check JP3 write-enable jumper).\r\n");
        printf("Press any key...\r\n");
        (void)mcInputchar();
        return 1;
    }

    /* Stage 3: Interactive Menu */
    printf("Select image to flash:\r\n");
    printf("  [1] /MEMMON_R.BIN   -> 0x00E50000 (max 128 KB)\r\n");
    printf("  [2] /XTUI_R.BIN     -> 0x00E70000 (max 256 KB)\r\n");
    printf("  [3] /EMUTOS.BIN     -> 0x00EB0000 / 0x00EC0000 (max 320 KB)\r\n");
    printf("  [4] /ROSCO_M68K.BIN -> 0x00E00000 Boot BIOS (max 320 KB)\r\n");
    printf("  [Q] Quit\r\n");
    printf("Choice [1-4/Q]: ");

    char sel = (char)mcInputchar();
    printf("%c\r\n\r\n", sel);

    const char *fname = NULL;
    const char *alt_fname = NULL;
    uint32_t target_offset = 0;
    uint32_t max_size = 0;
    bool is_emutos = false;
    bool is_bios = false;

    if (sel == '1') {
        fname = "/MEMMON_R.BIN";
        target_offset = MEMMON_OFFSET;
        max_size = MEMMON_MAX_SIZE;
    } else if (sel == '2') {
        fname = "/XTUI_R.BIN";
        target_offset = XTUI_OFFSET;
        max_size = XTUI_MAX_SIZE;
    } else if (sel == '3') {
        fname = "/EMUTOS.BIN";
        alt_fname = "/EMUTOS_R.BIN";
        target_offset = EMUTOS_OFFSET_EB;
        max_size = 0x00050000UL;
        is_emutos = true;
    } else if (sel == '4') {
        fname = "/ROSCO_M68K.BIN";
        alt_fname = "/BIOS.BIN";
        target_offset = BIOS_OFFSET;
        max_size = BIOS_MAX_SIZE;
        is_bios = true;
    } else {
        printf("Aborted.\r\n");
        return 0;
    }

    /* Stage 4: Mount SD & read binary into ROSCO_STAGE_ADDR (0x00100000) */
    if (!SD_check_support() || !SD_FAT_initialize()) {
        *(volatile uint8_t *)0x00F0000BUL = 0x08U;
        printf("ERROR: SD card initialization failed.\r\n");
        return 1;
    }
    *(volatile uint8_t *)0x00F0000BUL = 0x08U;

    FL_FILE *f = fl_fopen(fname, "r");
    if (!f && alt_fname) {
        f = fl_fopen(alt_fname, "r");
        if (f) fname = alt_fname;
    }
    if (!f) {
        printf("ERROR: %s not found on SD card.\r\n", fname);
        return 1;
    }

    fl_fseek(f, 0L, SEEK_END);
    uint32_t sz = (uint32_t)fl_ftell(f);
    fl_fseek(f, 0L, SEEK_SET);

    if (sz == 0 || sz > max_size || sz > ROSCO_STAGE_MAX_BYTES) {
        printf("ERROR: Invalid %s size (%lu bytes; max %lu).\r\n", fname, (unsigned long)sz, (unsigned long)max_size);
        fl_fclose(f);
        return 1;
    }
    if (sz & 1UL) sz++;

    uint8_t *buffer = (uint8_t *)ROSCO_STAGE_ADDR;
    if (fl_fread(buffer, 1, (int)sz, f) != (int)sz) {
        printf("ERROR: Failed reading %s.\r\n", fname);
        fl_fclose(f);
        return 1;
    }
    fl_fclose(f);

    if (is_emutos && sz >= 8) {
        uint32_t reset_pc = ((uint32_t)buffer[4] << 24) | ((uint32_t)buffer[5] << 16) | ((uint32_t)buffer[6] << 8) |
                            (uint32_t)buffer[7];
        if ((reset_pc & 0xFFFF0000UL) == 0x00EC0000UL) {
            target_offset = EMUTOS_OFFSET_EC;
            max_size = 0x00040000UL;
            if (sz > max_size) {
                printf("ERROR: %s (%lu bytes) exceeds 256 KB slot at 0x00EC0000.\r\n", fname, (unsigned long)sz);
                return 1;
            }
        }
    }

    /* Stage 5: Confirm, Erase, Program & Verify */
    uint32_t target_addr = ROM_BASE + target_offset;
    uint32_t start_sector = target_offset / (SST_SECT_SIZE * 2UL);
    uint32_t end_sector = start_sector + ((sz + 8191UL) / 8192UL) - 1;

    if (is_bios) {
        printf("WARNING: Replacing primary boot BIOS at 0x00E00000!\r\n");
    }
    printf("Loaded %s (%lu bytes). Press 'Y' to flash 0x%08lX: ", fname, (unsigned long)sz, (unsigned long)target_addr);
    char c = (char)mcInputchar();
    printf("%c\r\n", c);
    if (c != 'Y' && c != 'y') {
        printf("Aborted.\r\n");
        return 0;
    }

    printf("Flashing 0x%08lX (sectors %lu..%lu) - DO NOT POWER OFF...\r\n", (unsigned long)target_addr,
           (unsigned long)start_sector, (unsigned long)end_sector);

    intr_mask = mcDisableInterrupts();
    bool ok = write_rom_slot(target_offset, buffer, sz);
    mcEnableInterrupts(intr_mask);

    if (!ok) {
        printf("ERROR: Flash write failed!\r\n");
        return 1;
    }

    const volatile uint8_t *rom = (const volatile uint8_t *)(uintptr_t)target_addr;
    for (uint32_t i = 0; i < sz; i++) {
        if (rom[i] != buffer[i]) {
            printf("ERROR: Verify mismatch at 0x%08lX (got 0x%02X, expected 0x%02X)\r\n",
                   (unsigned long)(target_addr + i), rom[i], buffer[i]);
            return 1;
        }
    }

    printf("SUCCESS! Verified %lu bytes at 0x%08lX.\r\n", (unsigned long)sz, (unsigned long)target_addr);
    printf("Press any key to return...\r\n");
    (void)mcInputchar();
    return 0;
}
