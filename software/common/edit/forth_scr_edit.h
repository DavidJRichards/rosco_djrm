#ifndef FORTH_SCR_EDIT_H
#define FORTH_SCR_EDIT_H

#include <stdbool.h>
#include <stdint.h>

#define FORTH_SCR_LINES       16
#define FORTH_SCR_COLS        64
#define FORTH_SCR_BLOCK_BYTES 1024U
#define FORTH_SCR_FILE_STRIDE 1040U  /* 16 lines * (64 ASCII chars + '\n') */

/* Read or write one 1024-byte FORTH screen from a padded 1040-byte/screen FAT32 file */
void forth_rw_block_file(const char *scr_path, uint8_t *addr, uint16_t blk, uint16_t is_read);

/* Full-screen Xosera 16x64 FORTH screen editor (PgUp/PgDn steps screens, Ctrl+S saves) */
void forth_screen_editor_file(const char *scr_path, uint16_t scr_num);

#endif /* FORTH_SCR_EDIT_H */
