#ifndef ROSCO_IO_IRQ_H
#define ROSCO_IO_IRQ_H

#include <stdbool.h>
#include <stdint.h>

/* Returns true when the push-button on PLD Pin 11 (0x00F0004D Bit 1) is pressed */
bool rio_button_pressed(void);

/* Installs/removes level-safe IRQ2 (JP3 Pin 28, Vector 26) counter ISR */
void rio_irq2_enable(void);
void rio_irq2_disable(void);
void rio_irq2_rearm(void);
uint32_t rio_irq2_count(void);

#endif
