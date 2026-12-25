#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <machine.h>

#define MON_DUART_SRA   ((volatile uint8_t *)0x00F00003UL)
#define MON_DUART_RHRA  ((volatile uint8_t *)0x00F00007UL)
#define MON_DUART_TBA   ((volatile uint8_t *)0x00F00007UL)
#define MON_DUART_SRB   ((volatile uint8_t *)0x00F00013UL)
#define MON_DUART_CRB   ((volatile uint8_t *)0x00F00015UL)
#define MON_DUART_RHRB  ((volatile uint8_t *)0x00F00017UL)

static void ser_putc(char c) {
    while ((*MON_DUART_SRA & 0x04U) == 0) { }
    *MON_DUART_TBA = (uint8_t)c;
}

/* Output simultaneously to DUART Channel A serial AND active firmware console (VGA) */
static void dual_puts(const char *s) {
    const char *p = s;
    while (*p) {
        ser_putc(*p++);
    }
    mcPrint((char *)s);
}

void kmain(void) {
    char line[96];
    uint8_t state = 0; /* 0=idle, 1=mouse_dx, 2=mouse_dy, 3=kbd_sc */
    uint8_t mhdr  = 0;
    int8_t  mdx   = 0;

    uint32_t ok_kbd    = 0;
    uint32_t ok_mouse  = 0;
    uint32_t err_sync  = 0;
    uint32_t err_duart = 0;

    dual_puts("================================================\r\n");
    dual_puts(" rosco_m68k Framed IKBD Packet & Error Monitor  \r\n");
    dual_puts(" Watching DUART Channel B @ 115200 8N1          \r\n");
    dual_puts(" Press 'q' on serial to exit, 'c' to clear      \r\n");
    dual_puts("================================================\r\n");

    /* Mask interrupts while polling Channel B directly so TSR never steals bytes */
    uint16_t saved_sr = 0;
    __asm__ volatile ("move.w %%sr, %0\n\tori.w #0x0700, %%sr" : "=d"(saved_sr) :: "cc");

    /* Drain any stale bytes before starting */
    while ((*MON_DUART_SRB & 0x01U) != 0) (void)*MON_DUART_RHRB;

    while (1) {
        /* Exit cleanly if 'q' or 'Q' pressed on serial console (Channel A) */
        if ((*MON_DUART_SRA & 0x01U) != 0) {
            uint8_t c = *MON_DUART_RHRA;
            if (c == 'q' || c == 'Q') break;
            if (c == 'c' || c == 'C') {
                ok_kbd = ok_mouse = err_sync = err_duart = 0;
                dual_puts("--- Counters cleared ---\r\n");
            }
        }

        uint8_t srb = *MON_DUART_SRB;
        if (srb & 0x70U) { /* Overrun (0x20), Parity (0x40), or Framing (0x10) error */
            err_duart++;
            snprintf(line, sizeof(line),
                     "[DUART ERR #%lu] SRB=0x%02X (flushing FIFO, resetting state %u->0)\r\n",
                     (unsigned long)err_duart, srb, state);
            dual_puts(line);
            while ((*MON_DUART_SRB & 0x01U) != 0) (void)*MON_DUART_RHRB;
            *MON_DUART_CRB = 0x40U;
            state = 0;
            continue;
        }

        if ((srb & 0x01U) == 0) continue;

        uint8_t b = *MON_DUART_RHRB;

        if (state == 0) {
            if (b == 0xF6U) {
                state = 3;
            } else if (b >= 0xF8U && b <= 0xFBU) {
                mhdr  = b;
                state = 1;
            } else {
                err_sync++;
                snprintf(line, sizeof(line),
                         "[BAD SYNC #%lu] Unexpected byte 0x%02X in IDLE state\r\n",
                         (unsigned long)err_sync, b);
                dual_puts(line);
            }
        } else if (state == 1) {
            if (b >= 0xF6U && b <= 0xFBU) {
                err_sync++;
                snprintf(line, sizeof(line),
                         "[COLLISION #%lu] Mouse dx=0x%02X collides with header range!\r\n",
                         (unsigned long)err_sync, b);
                dual_puts(line);
            }
            mdx   = (int8_t)b;
            state = 2;
        } else if (state == 2) {
            if (b >= 0xF6U && b <= 0xFBU) {
                err_sync++;
                snprintf(line, sizeof(line),
                         "[COLLISION #%lu] Mouse dy=0x%02X collides with header range!\r\n",
                         (unsigned long)err_sync, b);
                dual_puts(line);
            }
            int8_t mdy = (int8_t)b;
            ok_mouse++;
            if ((mhdr & 0x03U) != 0 || (ok_mouse % 10U) == 0) {
                snprintf(line, sizeof(line),
                         "[MOUSE #%lu] hdr=0x%02X (L=%u R=%u) dx=%+d dy=%+d  (errs=%lu)\r\n",
                         (unsigned long)ok_mouse, mhdr,
                         (mhdr >> 1) & 1U, mhdr & 1U, (int)mdx, (int)mdy,
                         (unsigned long)(err_sync + err_duart));
                dual_puts(line);
            }
            state = 0;
        } else if (state == 3) {
            uint8_t sc  = b & 0x7FU;
            bool    rel = (b & 0x80U) != 0;
            if (sc == 0x00U || sc > 0x64U) {
                err_sync++;
                snprintf(line, sizeof(line),
                         "[BAD SCANCODE #%lu] raw=0x%02X (sc=0x%02X)\r\n",
                         (unsigned long)err_sync, b, sc);
                dual_puts(line);
            } else {
                ok_kbd++;
                snprintf(line, sizeof(line),
                         "[KBD #%lu] %s sc=0x%02X (raw=0x%02X)  (errs=%lu)\r\n",
                         (unsigned long)ok_kbd, rel ? "BREAK" : "MAKE ",
                         sc, b, (unsigned long)(err_sync + err_duart));
                dual_puts(line);
            }
            state = 0;
        }
    }

    __asm__ volatile ("move.w %0, %%sr" :: "d"(saved_sr) : "cc");

    snprintf(line, sizeof(line),
             "\r\nSummary: KBD=%lu  MOUSE=%lu  SYNC_ERR=%lu  DUART_ERR=%lu\r\n",
             (unsigned long)ok_kbd, (unsigned long)ok_mouse,
             (unsigned long)err_sync, (unsigned long)err_duart);
    dual_puts(line);
}
