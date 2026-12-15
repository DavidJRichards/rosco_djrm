#ifndef BOOT_NVRAM_H
#define BOOT_NVRAM_H

#include <stdbool.h>
#include <stdint.h>

#define BOOT_NV_MAGIC0      'R'
#define BOOT_NV_MAGIC1      'B'
#define BOOT_NV_BASE_REG    0x08U
#define BOOT_NV_CUSTOM_LEN  18U

typedef struct {
    char    vid_mode;                      /* '0'..'4' (default '2') */
    char    boot_sel;                      /* 'S'=Shell, 'M'=Memmon, 'C'=Custom */
    uint8_t auto_save;                     /* 1 = remember last interactive pick */
    char    custom_bin[BOOT_NV_CUSTOM_LEN]; /* e.g. "/EXPTEST.BIN" */
} boot_nvram_cfg_t;

/* Loads config from DS1307 NVRAM (0x08..0x1F); returns true if valid NVRAM found */
bool boot_nvram_load(boot_nvram_cfg_t *cfg);

/* Saves config + checksum to DS1307 NVRAM (0x08..0x1F); returns false if RTC absent */
bool boot_nvram_save(const boot_nvram_cfg_t *cfg);

/* Fills cfg with factory defaults ('2', 'S', auto_save=1, "/EXPTEST.BIN") */
void boot_nvram_defaults(boot_nvram_cfg_t *cfg);

#endif
