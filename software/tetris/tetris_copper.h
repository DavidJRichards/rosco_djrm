#ifndef TETRIS_COPPER_H
#define TETRIS_COPPER_H

#include <stdint.h>
#include <stdbool.h>

/* Initialize Xosera Copper and upload initial sky gradient */
void copper_init(void);

/* Update Copper list for current level theme and optional line-clear raster bar */
void copper_update(uint8_t level, int flash_row, uint8_t flash_timer);

/* Disable Copper and restore Palette A entry 1 before exiting to console */
void copper_shutdown(void);

#endif /* TETRIS_COPPER_H */
