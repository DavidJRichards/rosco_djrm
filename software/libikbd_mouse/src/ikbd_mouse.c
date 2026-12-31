#include "ikbd_mouse.h"
#include <machine.h>

#define TSR_MAGIC_LONG 0x494B4244UL /* 'IKBD' */
#define MOUSE_BTN_RAM (*(volatile uint8_t *)0x000003FCUL)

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

    /* Clear any stale latched click bits */
    MOUSE_BTN_RAM &= 0x03U;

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
        int16_t sw = m->max_x + 1;
        int16_t sh = m->max_y + 1;
        m->tsr->mouse_x = (sw > 0) ? (int16_t)(((int32_t)x * 640) / sw) : x;
        m->tsr->mouse_y = (sh > 0) ? (int16_t)(((int32_t)y * 480) / sh) : y;
    }
}

void mouse_update(mouse_t *m) {
    if (!m->tsr) return;

    /* Drain DUART Channel B via firmware poll */
    (void)mcCheckchar();

    int16_t raw_x = m->tsr->mouse_x;
    int16_t raw_y = m->tsr->mouse_y;
    if (raw_x < 0)
        raw_x = 0;
    else if (raw_x > 639)
        raw_x = 639;
    if (raw_y < 0)
        raw_y = 0;
    else if (raw_y > 479)
        raw_y = 479;

    int16_t sw = m->max_x + 1;
    int16_t sh = m->max_y + 1;
    int16_t sx = (int16_t)(((int32_t)raw_x * sw) / 640);
    int16_t sy = (int16_t)(((int32_t)raw_y * sh) / 480);
    if (sx > m->max_x) sx = m->max_x;
    if (sy > m->max_y) sy = m->max_y;

    m->x = sx;
    m->y = sy;

    /* Read instantaneous buttons (bits 1:0) + TSR latched click edges (bit 7=L, bit 6=R) */
    uint8_t btn_reg = MOUSE_BTN_RAM;
    uint8_t live = btn_reg & 0x03U;
    uint8_t latched = 0;

    if (btn_reg & 0x80U) latched |= MOUSE_BTN_LEFT;
    if (btn_reg & 0x40U) latched |= MOUSE_BTN_RIGHT;
    if (btn_reg & 0xC0U) {
        MOUSE_BTN_RAM = live; /* Consume latched click bits */
    }

    m->prev_buttons = m->buttons;
    /* Report latched click on this frame even if button was already released */
    m->buttons = live | (latched & ~m->prev_buttons);
    m->raw_buttons = live;
}
