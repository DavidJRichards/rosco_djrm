#include "rosco_ds18b20.h"
#include "rosco_delay.h"

#define OW_WR_PTR ((volatile uint8_t *)0x00F00043)
#define OW_RD_PTR ((volatile uint8_t *)0x00F0004F)
#define I2C_IDLE  0x03
#define OW_BIT    0x04
#define OW_RD_BIT 0x02

#define OW_LOW()     (*OW_WR_PTR = I2C_IDLE)
#define OW_RELEASE() (*OW_WR_PTR = (I2C_IDLE | OW_BIT))
#define OW_SAMPLE()  ((*OW_RD_PTR & OW_RD_BIT) != 0)

static void ow_delay_us(uint32_t us) {
    rdelay_us(us);
}

static uint32_t saved_ow_cacr = 0;

static inline uint16_t ow_irq_save(void) {
    uint16_t sr;
    __asm__ volatile ("move.w %%sr, %0\n\tori.w #0x0700, %%sr" : "=d"(sr) : : "cc");
#if defined(__mc68030__)
    uint32_t zero = 0;
    __asm__ volatile ("movec %%cacr, %0\n\tmovec %1, %%cacr" : "=d"(saved_ow_cacr) : "d"(zero));
#endif
    return sr;
}

static inline void ow_irq_restore(uint16_t sr) {
#if defined(__mc68030__)
    __asm__ volatile ("movec %0, %%cacr" : : "d"(saved_ow_cacr));
#endif
    __asm__ volatile ("move.w %0, %%sr" : : "d"(sr) : "cc");
}
#if 1
static bool ow_reset(void) {
    uint16_t sr = ow_irq_save();
    OW_LOW();
    ow_delay_us(500);
    OW_RELEASE();
    ow_delay_us(70);
    bool presence = !OW_SAMPLE();
    ow_delay_us(420);
    ow_irq_restore(sr);
    return presence;
}

static uint8_t ow_read_bit(void) {
    OW_LOW();
    rdelay_us(2);
    OW_RELEASE();
    rdelay_us(2);
    uint8_t bit = OW_SAMPLE() ? 1 : 0;
    rdelay_us(60);
    return bit;
}
#else
static bool ow_reset(void) {
    uint16_t sr = ow_irq_save();
    OW_LOW();
    ow_delay_us(480);
    OW_RELEASE();
    ow_delay_us(45);
    bool presence = !OW_SAMPLE();
    ow_delay_us(410);
    ow_irq_restore(sr);
    return presence;
}

static uint8_t ow_read_bit(void) {
    OW_LOW();
    rdelay_us(2);
    OW_RELEASE();
    rdelay_us(3);
    uint8_t bit = OW_SAMPLE() ? 1 : 0;
    rdelay_us(60);
    return bit;
}
#endif

static void ow_write_bit(uint8_t bit) {
    OW_LOW();
    if (bit) {
        rdelay_us(3);
        OW_RELEASE();
        rdelay_us(65);
    } else {
        rdelay_us(65);
        OW_RELEASE();
        rdelay_us(5);
    }
}

static void ow_write_byte(uint8_t byte) {
    uint16_t sr = ow_irq_save();
    for (int i = 0; i < 8; i++) {
        ow_write_bit((byte >> i) & 0x01);
    }
    ow_irq_restore(sr);
}

static uint8_t ow_read_byte(void) {
    uint16_t sr = ow_irq_save();
    uint8_t byte = 0;
    for (int i = 0; i < 8; i++) {
        if (ow_read_bit()) byte |= (uint8_t)(1U << i);
    }
    ow_irq_restore(sr);
    return byte;
}

static uint8_t ow_crc8(const uint8_t *data, uint8_t len) {
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++) {
        uint8_t inbyte = *(data + i);
        for (uint8_t j = 0; j < 8; j++) {
            uint8_t mix = (crc ^ inbyte) & 0x01;
            crc >>= 1;
            if (mix) crc ^= 0x8C;
            inbyte >>= 1;
        }
    }
    return crc;
}

bool ds18b20_read_rom(uint8_t rom_out[8]) {
    if (!ow_reset()) return false;
    ow_write_byte(0x33);
    for (uint8_t i = 0; i < 8; i++) {
        *(rom_out + i) = ow_read_byte();
    }
    return ow_crc8(rom_out, 7) == *(rom_out + 7);
}

#if 0
bool ds18b20_read_temp_tenths(int16_t *tenths_c) {
    if (!ow_reset()) return false;
    ow_write_byte(0xCC);
    ow_write_byte(0x44);

    rdelay_ms(800);

    if (!ow_reset()) return false;
    ow_write_byte(0xCC);
    ow_write_byte(0xBE);

    uint8_t lsb = ow_read_byte();
    uint8_t msb = ow_read_byte();
    int16_t raw = (int16_t)((msb << 8) | lsb);

    *tenths_c = (int16_t)((raw * 10) / 16);
    return true;
}
#else
bool ds18b20_read_temp_tenths(int16_t *tenths_c) {
    OW_RELEASE();
    rdelay_us(50);

    if (!ow_reset()) return false;
    ow_write_byte(0xCC); /* Skip ROM */
    ow_write_byte(0x44); /* Convert T */

    /* Undisturbed 800 ms wait (works in both 3-wire and parasitic power modes) */
    rdelay_ms(800);

    if (!ow_reset()) return false;
    ow_write_byte(0xCC); /* Skip ROM */
    ow_write_byte(0xBE); /* Read Scratchpad */

    uint8_t sp[9];
    for (uint8_t i = 0; i < 9; i++) {
        sp[i] = ow_read_byte();
    }
    if (ow_crc8(sp, 8) != sp[8]) {
        return false;
    }

    int16_t raw = (int16_t)((sp[1] << 8) | sp[0]);
    *tenths_c = (int16_t)((raw * 10) / 16);
    return true;
}
#endif
