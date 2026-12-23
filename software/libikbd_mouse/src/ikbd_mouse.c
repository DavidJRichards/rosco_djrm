#include "ikbd_mouse.h"
#include <machine.h>

#define TSR_MAGIC_LONG 0x494B4244UL /* 'IKBD' */

static volatile ikbd_tsr_state_t *find_ikbd_tsr(void) {
    /* _EFP_INPUTCHAR points directly to tsr_efp_recvchar inside the resident TSR */
    uint32_t entry = (uint32_t)(uintptr_t)_EFP_INPUTCHAR;

    /* Sanity-check that _EFP_INPUTCHAR points into RAM (below ROM at 0x00E00000) */
    if (entry < 0x00010000UL || entry >= 0x00E00000UL) {
        return 0;
    }

    /* tsr_state_area sits at the end of the resident TSR blob after tsr_efp_recvchar */
    for (uint32_t addr = entry; addr < entry + 0x800UL; addr += 2) {
        if (*(volatile uint32_t *)addr == TSR_MAGIC_LONG) {
            return (volatile ikbd_tsr_state_t *)addr;
        }
    }
    return 0;
}

bool mouse_init(mouse_t *m, int16_t screen_w, int16_t screen_h) {
    m->tsr = find_ikbd_tsr();
    if (!m->tsr) {
        return false;
    }

    m->max_x = screen_w - 1;
    m->max_y = screen_h - 1;
    m->raw_buttons = 0;
    m->buttons = 0;
    m->prev_buttons = 0;

    mouse_set_pos(m, screen_w / 2, screen_h / 2);
    return true;
}

void mouse_set_pos(mouse_t *m, int16_t x, int16_t y) {
    if (x < 0) x = 0;
    if (x > m->max_x) x = m->max_x;
    if (y < 0) y = 0;
    if (y > m->max_y) y = m->max_y;

    m->x = x;
    m->y = y;

    if (m->tsr) {
        m->tsr->mouse_x = x;
        m->tsr->mouse_y = y;
    }
}

void mouse_update(mouse_t *m) {
    if (!m->tsr) return;

    /* Drain DUART Channel B via firmware poll */
    (void)mcCheckchar();

    int16_t rx = m->tsr->mouse_x;
    int16_t ry = m->tsr->mouse_y;

    if (rx < 0) { rx = 0; m->tsr->mouse_x = 0; }
    else if (rx > m->max_x) { rx = m->max_x; m->tsr->mouse_x = m->max_x; }

    if (ry < 0) { ry = 0; m->tsr->mouse_y = 0; }
    else if (ry > m->max_y) { ry = m->max_y; m->tsr->mouse_y = m->max_y; }

    m->x = rx;
    m->y = ry;

    uint8_t sample = m->tsr->mouse_btn;
    m->prev_buttons = m->buttons;
    /* Only accept a button state when two consecutive samples agree */
    m->buttons = (sample & m->raw_buttons) | (m->buttons & (sample | m->raw_buttons));
    m->raw_buttons = sample;
}