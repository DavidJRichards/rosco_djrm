#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "CH559.h"
#include "util.h"
#include "USBHost.h"
#include "uart.h"

SBIT(LED, 0x90, 6);      /* P1.6: USB HID activity LED */
SBIT(CAPS_LED, 0x90, 7); /* P1.7: Caps Lock LED */
static uint8_t __xdata cad_pulse_ms = 0;

uint8_t __xdata uartRxBuff[64];
uint8_t __xdata rxPos = 0;

/* Keyboard state, Lock LEDs (bit0=Num, bit1=Caps, bit2=Scroll), and Typematic Repeat */
static uint8_t __xdata prev_mods = 0;
static uint8_t __xdata prev_keys[6] = {0, 0, 0, 0, 0, 0};
static uint8_t __xdata kbd_led_mask = 0;
static uint8_t __xdata repeat_sc = 0;
static uint16_t __xdata repeat_timer = 0;
static uint8_t __xdata repeat_active = 0;

/* Mouse delta accumulator for ~30Hz IKBD reporting */
static int16_t __xdata mouse_acc_x = 0;
static int16_t __xdata mouse_acc_y = 0;
static uint8_t __xdata prev_usb_btns = 0;
static uint16_t __xdata mouse_ticks = 0;

/* USB HID Usage ID (0x00..0x64) -> Atari ST UK Scancode */
static const uint8_t __code hid_to_st[0x65] = {
    0x00, 0x00, 0x00, 0x00, 0x1E,                               /* 0x04: A */
    0x30,                                                       /* 0x05: B */
    0x2E,                                                       /* 0x06: C */
    0x20,                                                       /* 0x07: D */
    0x12,                                                       /* 0x08: E */
    0x21,                                                       /* 0x09: F */
    0x22,                                                       /* 0x0A: G */
    0x23,                                                       /* 0x0B: H */
    0x17,                                                       /* 0x0C: I */
    0x24,                                                       /* 0x0D: J */
    0x25,                                                       /* 0x0E: K */
    0x26,                                                       /* 0x0F: L */
    0x32,                                                       /* 0x10: M */
    0x31,                                                       /* 0x11: N */
    0x18,                                                       /* 0x12: O */
    0x19,                                                       /* 0x13: P */
    0x10,                                                       /* 0x14: Q */
    0x13,                                                       /* 0x15: R */
    0x1F,                                                       /* 0x16: S */
    0x14,                                                       /* 0x17: T */
    0x16,                                                       /* 0x18: U */
    0x2F,                                                       /* 0x19: V */
    0x11,                                                       /* 0x1A: W */
    0x2D,                                                       /* 0x1B: X */
    0x15,                                                       /* 0x1C: Y */
    0x2C,                                                       /* 0x1D: Z */
    0x02,                                                       /* 0x1E: 1 / ! */
    0x03,                                                       /* 0x1F: 2 / " (UK) */
    0x04,                                                       /* 0x20: 3 / £ (UK) */
    0x05,                                                       /* 0x21: 4 / $ */
    0x06,                                                       /* 0x22: 5 / % */
    0x07,                                                       /* 0x23: 6 / ^ */
    0x08,                                                       /* 0x24: 7 / & */
    0x09,                                                       /* 0x25: 8 / * */
    0x0A,                                                       /* 0x26: 9 / ( */
    0x0B,                                                       /* 0x27: 0 / ) */
    0x1C,                                                       /* 0x28: Enter */
    0x01,                                                       /* 0x29: Esc */
    0x0E,                                                       /* 0x2A: Backspace */
    0x0F,                                                       /* 0x2B: Tab */
    0x39,                                                       /* 0x2C: Space */
    0x0C,                                                       /* 0x2D: - / _ */
    0x0D,                                                       /* 0x2E: = / + */
    0x1A,                                                       /* 0x2F: [ / { */
    0x1B,                                                       /* 0x30: ] / } */
    0x2B,                                                       /* 0x31: # / ~ (US backslash position) */
    0x2B,                                                       /* 0x32: UK # / ~ (next to Enter) */
    0x27,                                                       /* 0x33: ; / : */
    0x28,                                                       /* 0x34: ' / @ (UK) */
    0x29,                                                       /* 0x35: ` / ¬ */
    0x33,                                                       /* 0x36: , / < */
    0x34,                                                       /* 0x37: . / > */
    0x35,                                                       /* 0x38: / / ? */
    0x3A,                                                       /* 0x39: Caps Lock */
    0x3B,                                                       /* 0x3A: F1 */
    0x3C,                                                       /* 0x3B: F2 */
    0x3D,                                                       /* 0x3C: F3 */
    0x3E,                                                       /* 0x3D: F4 */
    0x3F,                                                       /* 0x3E: F5 */
    0x40,                                                       /* 0x3F: F6 */
    0x41,                                                       /* 0x40: F7 */
    0x42,                                                       /* 0x41: F8 */
    0x43,                                                       /* 0x42: F9 */
    0x44,                                                       /* 0x43: F10 */
    0x00, 0x00, 0x00,                                           /* 0x44..0x46: F11, F12, PrintScreen */
    0x00,                                                       /* 0x47: Scroll Lock (handled via LED toggle) */
    0x00,                                                       /* 0x48: Pause */
    0x52,                                                       /* 0x49: Insert */
    0x47,                                                       /* 0x4A: Home */
    0x49,                                                       /* 0x4B: PageUp */
    0x53,                                                       /* 0x4C: Delete */
    0x4F,                                                       /* 0x4D: End */
    0x51,                                                       /* 0x4E: PageDown */
    0x4D,                                                       /* 0x4F: Right Arrow */
    0x4B,                                                       /* 0x50: Left Arrow */
    0x50,                                                       /* 0x51: Down Arrow */
    0x48,                                                       /* 0x52: Up Arrow */
    0x00,                                                       /* 0x53: Num Lock (handled via LED toggle) */
    0x35,                                                       /* 0x54: Keypad / */
    0x37,                                                       /* 0x55: Keypad * */
    0x0C,                                                       /* 0x56: Keypad - */
    0x0D,                                                       /* 0x57: Keypad + */
    0x1C,                                                       /* 0x58: Keypad Enter */
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, /* 0x59..0x62: Keypad 1..0 */
    0x34,                                                       /* 0x63: Keypad . */
    0x60                                                        /* 0x64: UK Non-US \ / | (next to Left Shift) */
};

static void tx_byte(uint8_t b) {
    putchar(b);
    delayUs(150);
}

static void tx_kbd(uint8_t sc) {
    tx_byte(0xF6U);
    tx_byte(sc);
}

static void emit_ikbd_mouse(uint8_t usb_btns, int16_t dx, int16_t dy) {
    int8_t sx, sy;
    uint8_t st_btns = 0;

    if (dx > 120) dx = 120;
    if (dx < -120) dx = -120;
    if (dy > 120) dy = 120;
    if (dy < -120) dy = -120;

    sx = (int8_t)dx;
    sy = (int8_t)(-dy);

    if ((uint8_t)sx >= 0xF6U && (uint8_t)sx <= 0xFBU) sx = -11;
    if ((uint8_t)sy >= 0xF6U && (uint8_t)sy <= 0xFBU) sy = -11;

    if (usb_btns & 0x01) st_btns |= 0x02;
    if (usb_btns & 0x02) st_btns |= 0x01;

    tx_byte((uint8_t)(0xF8U | st_btns));
    tx_byte((uint8_t)sx);
    tx_byte((uint8_t)sy);
}

void tickKeyboardRepeat(void) {
    /* Hold open-drain /RESET (P1.4) low and light both onboard LEDs (active-high) for 150 ms */
    if (cad_pulse_ms > 0) {
        LED = 1;
        CAPS_LED = 1;
        cad_pulse_ms--;
        if (cad_pulse_ms == 0) {
            P1_DIR &= ~(1 << 4);
            P1 |= (1 << 4);
            LED = 0;
            CAPS_LED = (kbd_led_mask & 0x02) ? 1 : 0; /* Restore true Caps Lock LED state */
        }
        return;
    }

    if (repeat_sc == 0) return;

    repeat_timer++;
    if (!repeat_active) {
        if (repeat_timer >= 500) { /* Exact 500 ms initial delay */
            repeat_active = 1;
            repeat_timer = 0;
            tx_kbd(repeat_sc);
        }
    } else {
        if (repeat_timer >= 40) { /* Exact 40 ms repeat rate (25 cps) */
            repeat_timer = 0;
            tx_kbd(repeat_sc);
        }
    }
}

static void handle_usb_keyboard(const uint8_t __xdata *rep, uint16_t len) {
    uint8_t mods, changed, i, j, k, sc;
    uint8_t led_changed = 0;
    if (len < 8) return;

    mods = rep[0];
    changed = mods ^ prev_mods;

    if (changed & 0x01) tx_kbd((mods & 0x01) ? 0x1D : (0x1D | 0x80));
    if (changed & 0x10) tx_kbd((mods & 0x10) ? 0x1D : (0x1D | 0x80));
    if (changed & 0x02) tx_kbd((mods & 0x02) ? 0x2A : (0x2A | 0x80));
    if (changed & 0x20) tx_kbd((mods & 0x20) ? 0x36 : (0x36 | 0x80));
    if (changed & 0x04) tx_kbd((mods & 0x04) ? 0x38 : (0x38 | 0x80));
    if (changed & 0x40) tx_kbd((mods & 0x40) ? 0x38 : (0x38 | 0x80));
    prev_mods = mods;

    /* Released keys */
    for (i = 0; i < 6; i++) {
        k = prev_keys[i];
        if (k >= 0x04 && k < 0x65) {
            uint8_t still_down = 0;
            for (j = 2; j < 8; j++) {
                if (rep[j] == k) {
                    still_down = 1;
                    break;
                }
            }
            if (!still_down) {
                sc = hid_to_st[k];
                if (sc) {
                    tx_kbd((uint8_t)(sc | 0x80));
                    if (sc == repeat_sc) {
                        repeat_sc = 0;
                        repeat_active = 0;
                        repeat_timer = 0;
                    }
                }
            }
        }
    }

    /* Newly pressed keys */
    for (j = 2; j < 8; j++) {
        k = rep[j];
        if (k >= 0x04 && k < 0x65) {
            uint8_t was_down = 0;
            for (i = 0; i < 6; i++) {
                if (prev_keys[i] == k) {
                    was_down = 1;
                    break;
                }
            }
            if (!was_down) {
                /* Ctrl (0x11) + Alt/AltGr/GUI (0xCC) + Delete (0x4C or KP . 0x63) */
                if ((mods & 0x11) && (mods & 0xCC) && (k == 0x4C || k == 0x63)) {
                    P1 &= ~(1 << 4);
                    P1_DIR |= (1 << 4); /* Pull P1.4 low (open-drain reset) */
                    cad_pulse_ms = 150; /* Hold low for 150 ms */
                    LED = 1;            /* Immediately light both onboard LEDs */
                    CAPS_LED = 1;
                    continue; /* Do not emit DEL keystroke on reset combo */
                }

                if (k == 0x53) {
                    kbd_led_mask ^= 0x01;
                    led_changed = 1;
                } /* Num Lock */
                if (k == 0x39) {
                    kbd_led_mask ^= 0x02;
                    led_changed = 1;
                } /* Caps Lock */
                if (k == 0x47) {
                    kbd_led_mask ^= 0x04;
                    led_changed = 1;
                } /* Scroll Lock */

                sc = hid_to_st[k];
                if (sc) {
                    tx_kbd(sc);
                    if (k != 0x39 && k != 0x53 && k != 0x47) {
                        repeat_sc = sc;
                        repeat_active = 0;
                        repeat_timer = 0;
                    }
                }
            }
        }
    }

    for (i = 0; i < 6; i++)
        prev_keys[i] = rep[2 + i];

    if (led_changed) {
        CAPS_LED = (kbd_led_mask & 0x02) ? 1 : 0; /* P1.7 active-high onboard Caps Lock LED */
        setHIDKeyboardLEDs(kbd_led_mask);
        tx_byte(0xF7);
        tx_byte(kbd_led_mask);
    }
}

#if 1
static void handle_usb_mouse(const uint8_t __xdata *rep, uint16_t len) {
    uint8_t btns;
    int16_t dx, dy;
    if (len < 3) return;

    btns = rep[0] & 0x07;
    dx = (int8_t)rep[1];
    dy = (int8_t)rep[2];

    mouse_acc_x += dx;
    mouse_acc_y += dy;
    mouse_ticks++;

    if (btns != prev_usb_btns || mouse_ticks >= 8) {
        int16_t ax = (mouse_acc_x < 0) ? -mouse_acc_x : mouse_acc_x;
        int16_t ay = (mouse_acc_y < 0) ? -mouse_acc_y : mouse_acc_y;
        int16_t sx_mul = (ax > 16) ? 2 : 1;
        int16_t sy_mul = (ay > 16) ? 2 : 1;
        int16_t out_x = mouse_acc_x * sx_mul;
        int16_t out_y = mouse_acc_y * sy_mul;
        if (btns != prev_usb_btns || out_x != 0 || out_y != 0) {
            emit_ikbd_mouse(btns, out_x, out_y);
            mouse_acc_x = 0;
            mouse_acc_y = 0;
            prev_usb_btns = btns;
        }
        mouse_ticks = 0;
    }
}

#else
static void handle_usb_mouse(const uint8_t __xdata *rep, uint16_t len) {
    /* Temporary diagnostic: send 0xAA marker + len + first 6 bytes to ikbd_mon */
    uint8_t n = (len > 6) ? 6 : (uint8_t)len;
    tx_byte(0xAA);
    tx_byte(n);
    for (uint8_t i = 0; i < n; i++)
        tx_byte(rep[i]);
}
// alt
static void handle_usb_mouse(const uint8_t __xdata *rep, uint16_t len) {
    uint8_t btns;
    int16_t dx, dy;
    if (len < 3) return;

    /* Some wireless combo dongles prepend a 1-byte Report ID (0x01/0x02) on Interface 1 */
    if (len >= 4 && (rep[0] == 0x01 || rep[0] == 0x02) && (rep[1] & 0xF8) == 0) {
        btns = rep[1] & 0x07;
        dx = (int8_t)rep[2];
        dy = (int8_t)rep[3];
    } else {
        btns = rep[0] & 0x07;
        if (len >= 4 && (rep[3] == 0x00 || rep[3] == 0xFF) && ((rep[2] & 0x0F) == 0x00 || (rep[2] & 0x0F) == 0x0F)) {
            int16_t raw12_x = (int16_t)(((uint16_t)(rep[2] & 0x0F) << 8) | rep[1]);
            int16_t raw12_y = (int16_t)(((uint16_t)rep[3] << 4) | (rep[2] >> 4));
            if (raw12_x & 0x0800) raw12_x |= (int16_t)0xF000;
            if (raw12_y & 0x0800) raw12_y |= (int16_t)0xF000;
            dx = raw12_x;
            dy = raw12_y;
        } else {
            dx = (int8_t)rep[1];
            dy = (int8_t)rep[2];
        }
    }

    mouse_acc_x += dx;
    mouse_acc_y += dy;
    mouse_ticks++;

    if (btns != prev_usb_btns || mouse_ticks >= 16) {
        int16_t ax = (mouse_acc_x < 0) ? -mouse_acc_x : mouse_acc_x;
        int16_t ay = (mouse_acc_y < 0) ? -mouse_acc_y : mouse_acc_y;
        int16_t sx_mul = (ax > 10) ? 2 : 1;
        int16_t sy_mul = (ay > 10) ? 2 : 1;
        int16_t out_x = mouse_acc_x * sx_mul;
        int16_t out_y = mouse_acc_y * sy_mul;
        if (btns != prev_usb_btns || out_x != 0 || out_y != 0) {
            emit_ikbd_mouse(btns, out_x, out_y);
            mouse_acc_x = 0;
            mouse_acc_y = 0;
            prev_usb_btns = btns;
        }
        mouse_ticks = 0;
    }
}
#endif
void processUart() {
    while (RI) {
        RI = 0;
        uartRxBuff[rxPos] = SBUF;
        if (uartRxBuff[rxPos] == '\n' || rxPos >= 63) {
            if (uartRxBuff[0] == 'k' && uartRxBuff[1] == 'b') {
                runBootloader();
            }
            rxPos = 0;
        } else {
            rxPos++;
        }
    }
}

void sendProtocolMSG(unsigned char msgtype, unsigned short length, unsigned char type, unsigned char device,
                     unsigned char endpoint, unsigned char __xdata *msgbuffer) {
    (void)msgtype;
    (void)length;
    (void)type;
    (void)device;
    (void)endpoint;
    (void)msgbuffer;
}

void sendHidPollMSG(unsigned char msgtype, unsigned short length, unsigned char type, unsigned char device,
                    unsigned char endpoint, unsigned char __xdata *msgbuffer, unsigned char idVendorL,
                    unsigned char idVendorH, unsigned char idProductL, unsigned char idProductH) {
    (void)msgtype;
    (void)device;
    (void)endpoint;
    (void)idVendorL;
    (void)idVendorH;
    (void)idProductL;
    (void)idProductH;

    if (type == 0x06) {
        handle_usb_keyboard(msgbuffer, length);
    } else if (type == 0x02) {
        handle_usb_mouse(msgbuffer, length);
    }
}
