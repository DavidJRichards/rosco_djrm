#ifndef ROSCO_I2C_H
#define ROSCO_I2C_H

#include <stdbool.h>
#include <stdint.h>

void    ri2c_init(void);
void    ri2c_start(void);
void    ri2c_stop(void);
bool    ri2c_write_byte(uint8_t byte);
uint8_t ri2c_read_byte(bool ack);

/* High-level 8-bit register helpers */
bool ri2c_write_reg(uint8_t dev7, uint8_t reg, uint8_t val);
bool ri2c_read_regs(uint8_t dev7, uint8_t reg, uint8_t *buf, uint16_t len);
bool ri2c_probe(uint8_t addr7);

#endif
