#include "sd_part.h"
#include <string.h>
#include <sdfat.h>

static sd_part_info_t parts[SD_MAX_PARTITIONS];
static int  num_valid_parts = 0;
static int  active_part     = 0;
static bool sd_hw_ready     = false;

static bool is_fat_type(uint8_t t) {
    return (t == 0x01U || t == 0x04U || t == 0x06U ||
            t == 0x0BU || t == 0x0CU || t == 0x0EU);
}

static uint32_t read_le32(const uint8_t *p) {
    return ((uint32_t)p[0])       |
           ((uint32_t)p[1] << 8)  |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

int sd_part_read_media(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    SDCard *card = SD_FAT_get_sd_card();
    if (!card) return 0;

    for (uint32_t i = 0; i < sector_count; i++) {
        uint32_t lba = sector + i;
        uint8_t *dst = buffer + (i * 512U);
        if (!SD_read_block(card, lba, dst)) return 0;

        /* When fatfs_init() reads LBA 0 (MBR), expose active_part in Partition Slot 1 (offset 446) */
        if (lba == 0 && active_part > 0 && active_part < SD_MAX_PARTITIONS &&
            parts[active_part].valid && dst[510] == 0x55U && dst[511] == 0xAAU) {
            uint8_t *p1 = dst + 446;
            p1[4] = parts[active_part].type;
            write_le32(p1 + 8,  parts[active_part].lba_start);
            write_le32(p1 + 12, parts[active_part].sector_count);
        }
    }
    return 1;
}

static int sd_part_write_media(uint32_t sector, uint8_t *buffer, uint32_t sector_count) {
    SDCard *card = SD_FAT_get_sd_card();
    if (!card || sector == 0) return 0; /* Never allow FAT layer to overwrite physical MBR */

    for (uint32_t i = 0; i < sector_count; i++) {
        if (!SD_write_block(card, sector + i, buffer + (i * 512U))) return 0;
    }
    return 1;
}

bool sd_part_init(void) {
    if (!sd_hw_ready) {
        if (!SD_check_support() || !SD_FAT_initialize()) return false;
        sd_hw_ready = true;
    }

    memset(parts, 0, sizeof(parts));
    num_valid_parts = 0;
    active_part     = 0;

    SDCard *card = SD_FAT_get_sd_card();
    if (!card) return false;

    uint8_t mbr[512];
    if (!SD_read_block(card, 0, mbr)) return false;

    if (mbr[510] == 0x55U && mbr[511] == 0xAAU) {
        for (int i = 0; i < SD_MAX_PARTITIONS; i++) {
            const uint8_t *ent = mbr + 446 + (i * 16);
            uint8_t  ptype = ent[4];
            uint32_t lba   = read_le32(ent + 8);
            uint32_t cnt   = read_le32(ent + 12);
            if (is_fat_type(ptype) && lba > 0 && cnt > 0) {
                parts[i].valid        = true;
                parts[i].type         = ptype;
                parts[i].lba_start    = lba;
                parts[i].sector_count = cnt;
                num_valid_parts++;
            }
        }
    }

    /* Superfloppy / MBR-less card fallback */
    if (num_valid_parts == 0) {
        parts[0].valid        = true;
        parts[0].type         = 0x0BU;
        parts[0].lba_start    = 0;
        parts[0].sector_count = 0;
        num_valid_parts       = 1;
    }

    return true;
}

int sd_part_count(void) {
    return num_valid_parts;
}

const sd_part_info_t *sd_part_get_info(int index) {
    if (index < 0 || index >= SD_MAX_PARTITIONS) return (const sd_part_info_t *)0;
    return &parts[index];
}

int sd_part_current(void) {
    return active_part;
}

bool sd_part_mount(int index) {
    if (!sd_hw_ready && !sd_part_init()) return false;
    if (index < 0 || index >= SD_MAX_PARTITIONS || !parts[index].valid) return false;

    active_part = index;
    fl_shutdown();
    fl_init();
    return (fl_attach_media(sd_part_read_media, sd_part_write_media) == 0);
}
