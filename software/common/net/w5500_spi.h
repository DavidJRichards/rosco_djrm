#ifndef W5500_SPI_H
#define W5500_SPI_H

#include <stdint.h>

void     w5500_spi_init(void);
uint8_t  w5500_read_byte(uint16_t reg, uint8_t block);
void     w5500_write_byte(uint16_t reg, uint8_t block, uint8_t data);
uint16_t w5500_read_word(uint16_t reg, uint8_t block);
void     w5500_write_word(uint16_t reg, uint8_t block, uint16_t data);
void     w5500_read_bytes(uint16_t reg, uint8_t block, uint8_t *buf, uint16_t len);
void     w5500_write_bytes(uint16_t reg, uint8_t block, const uint8_t *buf, uint16_t len);

#endif
