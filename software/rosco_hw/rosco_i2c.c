#include "rosco_i2c.h"
#include "rosco_delay.h"

#define SERIAL_PORT_PTR ((volatile uint8_t *)0x00F00043)
#define I2C_SDA         0x01
#define I2C_SCL         0x02
#define OW_IDLE         0x04  /* Keep 1-Wire Pin 23 released HIGH */

static void ri2c_delay(void) {
    rdelay_us(5); /* ~90-100 kHz Standard-Mode I2C at any CPU clock */
}

static inline void ri2c_set(uint8_t lines) {
    *SERIAL_PORT_PTR = (uint8_t)(lines | OW_IDLE);
    ri2c_delay();
}

void ri2c_init(void) {
    ri2c_stop();
}

void ri2c_start(void) {
    ri2c_set(I2C_SDA | I2C_SCL);
    ri2c_set(I2C_SCL);
    ri2c_set(0x00);
}

void ri2c_stop(void) {
    ri2c_set(0x00);
    ri2c_set(I2C_SCL);
    ri2c_set(I2C_SDA | I2C_SCL);
    ri2c_delay(); /* Guarantee full tBUF bus-free time before next START */
}

bool ri2c_write_byte(uint8_t byte) {
    for (int i = 7; i >= 0; i--) {
        uint8_t sda = (byte & (1U << i)) ? I2C_SDA : 0x00;
        ri2c_set(sda);
        ri2c_set(sda | I2C_SCL);
        ri2c_set(sda);
    }
    ri2c_set(I2C_SDA);
    ri2c_set(I2C_SDA | I2C_SCL);
    bool ack = ((*SERIAL_PORT_PTR & I2C_SDA) == 0);
    ri2c_set(I2C_SDA);
    return ack;
}

uint8_t ri2c_read_byte(bool ack) {
    uint8_t byte = 0;
    ri2c_set(I2C_SDA);
    for (int i = 7; i >= 0; i--) {
        ri2c_set(I2C_SDA | I2C_SCL);
        if (*SERIAL_PORT_PTR & I2C_SDA) {
            byte |= (uint8_t)(1U << i);
        }
        ri2c_set(I2C_SDA);
    }
    uint8_t ack_bit = ack ? 0x00 : I2C_SDA;
    ri2c_set(ack_bit);
    ri2c_set(ack_bit | I2C_SCL);
    ri2c_set(ack_bit);
    ri2c_set(I2C_SDA);
    return byte;
}

bool ri2c_write_reg(uint8_t dev7, uint8_t reg, uint8_t val) {
    ri2c_start();
    bool ok = ri2c_write_byte((uint8_t)(dev7 << 1)) &&
              ri2c_write_byte(reg) &&
              ri2c_write_byte(val);
    ri2c_stop();
    return ok;
}

bool ri2c_read_regs(uint8_t dev7, uint8_t reg, uint8_t *buf, uint16_t len) {
    ri2c_start();
    if (!ri2c_write_byte((uint8_t)(dev7 << 1)) || !ri2c_write_byte(reg)) {
        ri2c_stop();
        return false;
    }
    ri2c_start();
    if (!ri2c_write_byte((uint8_t)((dev7 << 1) | 1))) {
        ri2c_stop();
        return false;
    }
    for (uint16_t i = 0; i < len; i++) {
        *(buf + i) = ri2c_read_byte(i + 1 < len);
    }
    ri2c_stop();
    return true;
}

bool ri2c_probe(uint8_t addr7) {
    ri2c_start();
    bool ack = ri2c_write_byte((uint8_t)(addr7 << 1));
    ri2c_stop();
    return ack;
}

