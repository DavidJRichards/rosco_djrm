#ifndef XRA_VIEW_H
#define XRA_VIEW_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    XRA_VIEW_OK         = 0,
    XRA_VIEW_ERR_OPEN   = 1,
    XRA_VIEW_ERR_HEADER = 2,
    XRA_VIEW_ERR_MODE   = 3
} xra_view_status_t;

/* Display a 320x240 or 424x240 8-bpp XRAW (.XRA) image full-screen on Xosera,
 * wait for a keypress, and restore the previous Xosera text/ANSI console state. */
xra_view_status_t xra_view_file(const char *full_path);

/* Restore Xosera text console and 16-color ANSI palette from saved width/tile_ctrl */
void xra_restore_text_console(uint16_t orig_width, uint16_t orig_tile_ctrl);

#endif /* XRA_VIEW_H */
