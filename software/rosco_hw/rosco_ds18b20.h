#ifndef ROSCO_DS18B20_H
#define ROSCO_DS18B20_H

#include <stdbool.h>
#include <stdint.h>

/* Reads 8-byte ROM ID (Family + 48-bit Serial + CRC8) and verifies CRC */
bool ds18b20_read_rom(uint8_t rom_out[8]);

/* Triggers 12-bit conversion (~800ms) and returns temperature in tenths of deg C (e.g. 185 = 18.5 C) */
bool ds18b20_read_temp_tenths(int16_t *tenths_c);

#endif
