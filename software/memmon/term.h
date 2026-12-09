#ifndef TERM_H
#define TERM_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

size_t mon_readline(char *buf, size_t max_len);
void print_char(char c);
void print_hex8(uint8_t val);
void print_hex16(uint16_t val);
void print_hex32(uint32_t val);

char *skip_spaces(char *p);
bool parse_hex(char **str, uint32_t *out);

#endif
