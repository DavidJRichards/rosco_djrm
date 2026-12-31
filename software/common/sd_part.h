#ifndef SD_PART_H
#define SD_PART_H

#include <stdbool.h>
#include <stdint.h>

#define SD_MAX_PARTITIONS 4

typedef struct {
    bool     valid;
    uint8_t  type;         /* MBR partition type (0x04, 0x06, 0x0B, 0x0C, 0x0E, etc.) */
    uint32_t lba_start;    /* Starting LBA sector */
    uint32_t sector_count; /* Total sectors in partition */
} sd_part_info_t;

/* Initialize SD card, scan MBR partition table (0..3), and mount partition 0. */
bool sd_part_init(void);

/* Return number of valid FAT partitions discovered (1..4, or 0 if SD not ready). */
int sd_part_count(void);

/* Return info struct for MBR slot 0..3. */
const sd_part_info_t *sd_part_get_info(int index);

/* Return currently mounted MBR partition slot (0..3). */
int sd_part_current(void);

/* Switch active FAT partition to MBR slot 0..3 (remounts via fl_attach_media). */
bool sd_part_mount(int index);

/* Sector reader suitable for fatfs_init() cluster fallback on the active partition. */
int sd_part_read_media(uint32_t sector, uint8_t *buffer, uint32_t sector_count);

#endif /* SD_PART_H */
