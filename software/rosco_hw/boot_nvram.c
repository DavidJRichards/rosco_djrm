#include "boot_nvram.h"
#include "rosco_i2c.h"

#define DS1307_I2C_ADDR 0x68U

static bool pld1_present(void) {
    uint8_t ok = 0;
    __asm__ volatile("move.l  0x00000008, %%a0\n\t"
                     "lea     1f(%%pc), %%a1\n\t"
                     "move.l  %%a1, 0x00000008\n\t"
                     "move.l  %%sp, %%a1\n\t"
                     "move.b  0x00F0004F, %%d0\n\t"
                     "moveq   #1, %0\n\t"
                     "1:\n\t"
                     "move.l  %%a1, %%sp\n\t"
                     "move.l  %%a0, 0x00000008\n\t"
                     : "+d"(ok)
                     :
                     : "d0", "a0", "a1", "cc", "memory");
    return ok != 0;
}

static uint8_t calc_crc8(const uint8_t *buf, uint32_t len) {
    uint8_t crc = 0x5AU;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80U) ? (uint8_t)((crc << 1) ^ 0x07U) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

void boot_nvram_defaults(boot_nvram_cfg_t *cfg) {
    cfg->vid_mode = '2';
    cfg->boot_sel = 'S';
    cfg->auto_save = 1;
    cfg->con_mode = 'A';
    const char *def_bin = "/EXPTEST.BIN";
    uint32_t i = 0;
    while (def_bin[i] != '\0' && i < BOOT_NV_CUSTOM_LEN - 1) {
        cfg->custom_bin[i] = def_bin[i];
        i++;
    }
    cfg->custom_bin[i] = '\0';
}

bool boot_nvram_load(boot_nvram_cfg_t *cfg) {
    boot_nvram_defaults(cfg);
    if (!pld1_present()) return false;

    ri2c_init();
    uint8_t raw[24];

    ri2c_start();
    if (!ri2c_write_byte((uint8_t)(DS1307_I2C_ADDR << 1)) || !ri2c_write_byte(BOOT_NV_BASE_REG)) {
        ri2c_stop();
        return false;
    }
    ri2c_start();
    if (!ri2c_write_byte((uint8_t)((DS1307_I2C_ADDR << 1) | 1U))) {
        ri2c_stop();
        return false;
    }
    for (int i = 0; i < 24; i++) {
        raw[i] = ri2c_read_byte(i < 23);
    }
    ri2c_stop();

    if (raw[0] != BOOT_NV_MAGIC0 || raw[1] != BOOT_NV_MAGIC1) return false;
    if (calc_crc8(raw, 23) != raw[23]) return false;

    char vm = (char)raw[2];
    char bs = (char)raw[3];
    if (vm >= '0' && vm <= '4') cfg->vid_mode = vm;
    if (bs == 'S' || bs == 'M' || bs == 'R' || bs == 'X' || bs == 'E' || bs == 'C') cfg->boot_sel = bs;
    cfg->auto_save = raw[4] ? 1U : 0U;

    char cm = (char)raw[5];
    if (cm == 'A' || cm == 'V' || cm == 'S') cfg->con_mode = cm;

    for (uint32_t i = 0; i < BOOT_NV_CUSTOM_LEN - 1; i++) {
        cfg->custom_bin[i] = (char)raw[6 + i];
    }
    cfg->custom_bin[BOOT_NV_CUSTOM_LEN - 1] = '\0';
    return true;
}

bool boot_nvram_save(const boot_nvram_cfg_t *cfg) {
    if (!pld1_present()) return false;

    ri2c_init();
    uint8_t raw[24];
    raw[0] = BOOT_NV_MAGIC0;
    raw[1] = BOOT_NV_MAGIC1;
    raw[2] = (uint8_t)cfg->vid_mode;
    raw[3] = (uint8_t)cfg->boot_sel;
    raw[4] = cfg->auto_save ? 1U : 0U;
    raw[5] = (uint8_t)cfg->con_mode;
    for (uint32_t i = 0; i < BOOT_NV_CUSTOM_LEN; i++) {
        raw[6 + i] = (uint8_t)cfg->custom_bin[i]; /* raw[6..22] */
    }
    raw[23] = calc_crc8(raw, 23);

    ri2c_start();
    if (!ri2c_write_byte((uint8_t)(DS1307_I2C_ADDR << 1)) || !ri2c_write_byte(BOOT_NV_BASE_REG)) {
        ri2c_stop();
        return false;
    }
    for (int i = 0; i < 24; i++) {
        if (!ri2c_write_byte(raw[i])) {
            ri2c_stop();
            return false;
        }
    }
    ri2c_stop();
    return true;
}
