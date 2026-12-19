#ifndef IKBD_MOUSE_H
#define IKBD_MOUSE_H

#include <stdint.h>
#include <stdbool.h>

#define MOUSE_BTN_RIGHT  (1 << 0)
#define MOUSE_BTN_LEFT   (1 << 1)

/* Exact 64-byte layout matching tsr_state_area in ikbd_tsr_resident.S */
typedef struct __attribute__((packed)) {
    uint32_t magic;         /* +0:  'IKBD' (0x494B4244) */
    uint8_t  mods;          /* +4:  Modifier keys bitmask */
    uint8_t  mstate;        /* +5:  IKBD mouse parser state */
    uint8_t  mhdr;          /* +6:  Last mouse header byte */
    uint8_t  khead;         /* +7:  Ring buffer head */
    uint8_t  ktail;         /* +8:  Ring buffer tail */
    uint8_t  led_state;     /* +9:  Red DUART LED state */
    uint8_t  rearm_cnt;     /* +10: IRQ2 cooldown counter */
    uint8_t  pad0;          /* +11: Alignment padding */
    uint32_t rtc_cnt;       /* +12: RTC IRQ2 hit counter */
    uint32_t old_vec27;     /* +16: Saved Level 3 vector */
    int16_t  mouse_x;       /* +20: Accumulated mouse X */
    int16_t  mouse_y;       /* +22: Accumulated mouse Y */
    uint8_t  mouse_btn;     /* +24: Mouse buttons (bit 1=Left, bit 0=Right) */
    uint8_t  mouse_pad;     /* +25: Reserved */
    uint8_t  reserved[6];   /* +26..31: Unused */
    uint8_t  kbuf[32];      /* +32..63: ASCII ring buffer */
} ikbd_tsr_state_t;

typedef struct {
    volatile ikbd_tsr_state_t *tsr;
    int16_t  x;
    int16_t  y;
    int16_t  max_x;
    int16_t  max_y;
    uint8_t  raw_buttons;   /* Previous sample for 2-frame debounce */
    uint8_t  buttons;       /* Debounced current button state */
    uint8_t  prev_buttons;  /* Debounced previous button state */
} mouse_t;

bool mouse_init(mouse_t *m, int16_t screen_w, int16_t screen_h);
void mouse_update(mouse_t *m);
void mouse_set_pos(mouse_t *m, int16_t x, int16_t y);

static inline bool mouse_down(const mouse_t *m, uint8_t btn) {
    return (m->buttons & btn) != 0;
}

static inline bool mouse_pressed(const mouse_t *m, uint8_t btn) {
    return ((m->buttons & btn) != 0) && ((m->prev_buttons & btn) == 0);
}

static inline bool mouse_released(const mouse_t *m, uint8_t btn) {
    return ((m->buttons & btn) == 0) && ((m->prev_buttons & btn) != 0);
}

#endif /* IKBD_MOUSE_H */

