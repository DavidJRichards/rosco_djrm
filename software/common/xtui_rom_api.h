#ifndef XTUI_ROM_API_H
#define XTUI_ROM_API_H

#include <stdbool.h>
#include <stdint.h>

#define XTUI_ROM_BASE_ADDR   0x00E70000UL
#define XTUI_ROM_MAGIC       0x58545549UL  /* "XTUI" */
#define XTUI_ROM_TABLE_ADDR  0x00E70008UL
#define XTUI_ROM_API_MAGIC   0x58415049UL  /* "XAPI" */
#define XTUI_ROM_API_VERSION 0x00010000UL  /* v1.0 */

typedef struct {
    uint32_t api_magic;    /* XTUI_ROM_API_MAGIC ("XAPI") */
    uint32_t api_version;  /* XTUI_ROM_API_VERSION */

    /* TUI Core & Modal Dialogs */
    void     (*tui_init)(void);
    void     (*tui_shutdown)(void);
    void     (*tui_clear)(uint8_t attr);
    void     (*tui_refresh)(void);
    uint8_t  (*tui_cols)(void);
    uint8_t  (*tui_rows)(void);
    void     (*tui_draw_box)(int x, int y, int w, int h, bool double_line, const char *title, uint8_t attr);
    void     (*tui_message_box)(const char *title, const char *line1, const char *line2);
    bool     (*tui_confirm_box)(const char *title, const char *line1, const char *line2);
    bool     (*tui_input_box)(const char *title, const char *prompt, char *buf, int max_len);

    /* Shared Editors & Viewers */
    bool     (*edit_text_file)(const char *path, int cols, int rows);
    void     (*edit_forth_screen)(const char *scr_path, uint16_t scr_num);
    void     (*rw_forth_block)(const char *scr_path, uint8_t *addr, uint16_t blk, uint16_t is_read);
    int      (*view_xra_file)(const char *full_path);

    /* E-Kermit & Monitor Shell */
    bool     (*kermit_get)(const char *dest_dir);
    bool     (*kermit_send)(const char *full_path, const char *file_name, uint32_t cluster, uint32_t file_size);
    void     (*mon_shell)(void);
} xtui_rom_api_t;

static inline const xtui_rom_api_t *xtui_rom_get_api(void) {
    uint32_t rom_magic = *(const volatile uint32_t *)(XTUI_ROM_BASE_ADDR + 4UL);
    if (rom_magic != XTUI_ROM_MAGIC) return (const xtui_rom_api_t *)0;

    const xtui_rom_api_t *api = (const xtui_rom_api_t *)XTUI_ROM_TABLE_ADDR;
    if (api->api_magic != XTUI_ROM_API_MAGIC) return (const xtui_rom_api_t *)0;
    return api;
}

static inline bool xtui_rom_available(void) {
    return (xtui_rom_get_api() != (const xtui_rom_api_t *)0);
}

#endif /* XTUI_ROM_API_H */
