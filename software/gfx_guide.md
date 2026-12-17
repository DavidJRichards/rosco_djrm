# Xosera `320×240` `4-bpp` Graphics Library Guide (`xclock_gfx`)

`xclock_gfx` (`xclock_gfx.h` / `xclock_gfx.c`) is a lightweight, zero-floating-point C graphics library for **rosco_m68k** and **Xosera**. It renders into a fast `320×240` `4-bpp` (`16-color`, `38,400-byte`) RAM framebuffer (`fb`), supports a secondary static background cache (`bg_fb`) for flicker-free partial redraws, and blits dirty rectangles over the 8-bit Xosera bus on demand.

---

## 1. Setting Up a New Project

### Directory & File Links
Create a new directory under `software/` (for example, `software/myapp/`) and symlink `xclock_gfx.h` and `xclock_gfx.c` so all projects share a single graphics driver:

```bash
mkdir -p ~/Documents/GitHub/rosco_djrm/software/myapp
cd ~/Documents/GitHub/rosco_djrm/software/myapp
ln -sf ../xclock/xclock_gfx.h xclock_gfx.h
ln -sf ../xclock/xclock_gfx.c xclock_gfx.c
```

### Minimal `Makefile`
Include Xosera's `common_xosera_m68k.mk` and add the `make sd` target for single-command builds and serial Kermit uploads:

```makefile
CPU=68030
PROGRAM=myapp
SOURCES=main.c xclock_gfx.c
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

include \$(XOSERA_M68K_API)/common_xosera_m68k.mk

PORT     := /dev/cu.usbserial-2130
BAUD     := 115200
SEND_CMD := ../tools/send_serial_cmd.py

.PHONY: sd upload term

sd: \$(PROGRAM).bin
	python3 \((SEND_CMD)\)(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l \$(PORT) -b (BAUD) -s (PROGRAM).bin

upload: \$(PROGRAM).bin
	kermit -i -l \$(PORT) -b (BAUD) -s (PROGRAM).bin

term:
	kermit -i -l (PORT) -b (BAUD) -c
```

---

## 2. Program Lifecycle & Minimal Template

Every program follows four clean steps:
1. **Save console state & switch video mode:** Call `gfx_init_320x240_4bpp(&saved_w, &saved_tc)` at the start of `kmain()`.
2. **Draw static UI & snapshot background:** Render borders, titles, and static gauges once, then call `gfx_save_background()` and `gfx_present()`.
3. **Animation / event loop:** Restore dirty regions with `gfx_restore_rect()`, draw moving elements, and push only the changed bounding box to Xosera VRAM via `gfx_present_rect()`.
4. **Restore Xosera text console:** Always call `gfx_restore_console(saved_w, saved_tc)` before returning to `memmon` (`030>`).

```c
#include <stdbool.h>
#include <stdint.h>
#include <machine.h>
#include "xclock_gfx.h"

void kmain(void) {
    uint16_t saved_w = 0, saved_tc = 0;
    gfx_init_320x240_4bpp(&saved_w, &saved_tc);

    /* 1. Draw static background elements */
    gfx_clear(COL_NAVY);
    gfx_draw_rect(8, 8, 304, 224, COL_CYAN);
    gfx_draw_str_5x7(20, 16, "MY XOSERA APP  [Q] QUIT", COL_YELLOW, 0xFF, 1);

    /* 2. Save static layer and present initial frame */
    gfx_save_background();
    gfx_present();

    int x = 40, dx = 2;

    /* 3. Main loop */
    while (true) {
        if (mcCheckchar()) {
            char ch = (char)mcReadchar();
            if (ch == 'q' || ch == 'Q' || ch == 27) {
                break;
            }
        }

        /* Erase previous sprite from static background */
        gfx_restore_rect(x - 12, 108, 28, 24);

        x += dx;
        if (x > 280 || x < 40) dx = -dx;

        /* Draw updated sprite and present only the dirty rectangle */
        gfx_fill_circle(x, 120, 10, COL_GREEN);
        gfx_present_rect(x - 14, 108, 32, 24);

        mcBusywait(30000);
    }

    /* 4. Cleanly restore text mode */
    gfx_restore_console(saved_w, saved_tc);
}
```

---

## 3. Color Palette (`0`–`15`)

`xclock_gfx` configures Xosera's 16-entry `CLUT` (`0x0`–`0xF`) with standard CGA/ANSI-inspired `12-bit` RGB colors (`0x0RGB`):

| Constant | Index | Color | Typical Use |
| :--- | :---: | :--- | :--- |
| `COL_BLACK` | `0` | Black | Panel backgrounds, shadows |
| `COL_BLUE` | `1` | Dark Blue | Deep fills, 3D faces |
| `COL_GREEN` | `2` | Bright Green | Active values, live curves, LEDs |
| `COL_CYAN` | `3` | Cyan | Borders, minute hand, highlights |
| `COL_RED` | `4` | Red | Alerts, sweep hand, active markers |
| `COL_MAGENTA` | `5` | Magenta | Accent fills |
| `COL_BROWN` | `6` | Brown / Amber | Warm tones |
| `COL_SILVER` | `7` | Light Gray | Subtitles, key legends |
| `COL_GRAY` | `8` | Dark Gray | Grid lines, rear/dimmed elements |
| `COL_LTBLUE` | `9` | Light Blue | Secondary highlights |
| `COL_LTGREEN` | `10` | Light Green | Secondary indicators |
| `COL_LTCYAN` | `11` | Light Cyan | Bright accents |
| `COL_LTRED` | `12` | Light Red | Warnings |
| `COL_YELLOW` | `13` | Yellow | Headers, historical data, max bounds |
| `COL_WHITE` | `14` | White | Primary text, active list rows, front vertices |
| `COL_NAVY` | `15` | Deep Navy | Screen outer backdrop |
| `COL_TEAL` | — | Alias (`3` / `1`) | Inner frames, unlit colons |
| `COL_DKGREEN` | — | Alias (`8` / `2`) | Unlit 7-segment ghost bars |
| `COL_OLIVE` | — | Alias (`6` / `8`) | Unlit seconds ghost bars |

*(Note: Pass `0xFF` as `bg_col` in `gfx_draw_str_5x7()` for transparent text background.)*

---

## 4. Graphics Primitives API Reference

### Display & Framebuffer Management
* **`void gfx_init_320x240_4bpp(uint16_t *saved_w, uint16_t *saved_tc)`**
  Saves the current Xosera console mode (`640×480` or `848×480`), loads the 16-color palette, and switches Xosera Playfield A into pixel-doubled `320×240` `4-bpp` bitmap mode (`160` bytes per scanline).
* **`void gfx_restore_console(uint16_t saved_w, uint16_t saved_tc)`**
  Restores the saved Xosera video width and text console configuration before returning to `memmon`.
* **`void gfx_clear(uint8_t col)`**
  Fills the entire `320×240` RAM framebuffer (`fb`) with palette index `col` (`0..15`).
* **`void gfx_present(void)`**
  Copies the entire `320×240` (`38,400-byte`) RAM framebuffer to Xosera VRAM.
* **`void gfx_present_rect(int x, int y, int w, int h)`**
  Clamps `(x, y, w, h)` to screen bounds (`0..319`, `0..239`), aligns horizontal byte pairs, and blits **only** that sub-rectangle to Xosera VRAM.
* **`void gfx_save_background(void)`**
  Copies the current `fb` contents into the secondary static background buffer (`bg_fb`).
* **`void gfx_restore_rect(int x, int y, int w, int h)`**
  Copies pixels from `bg_fb` back into `fb` inside `(x, y, w, h)` to erase moving sprites/hands without redrawing static UI.

### Pixel, Line & Shape Primitives
All drawing routines automatically clip coordinates safely to `0 <= x < 320` and `0 <= y < 240`.

* **`void gfx_pset(int x, int y, uint8_t col)`**
  Sets a single pixel at `(x, y)` to color `col` (handling upper/lower nibble packing in `fb`).
* **`void gfx_line(int x0, int y0, int x1, int y1, uint8_t col)`**
  Draws a 1-pixel-wide line from `(x0, y0)` to `(x1, y1)` using integer Bresenham stepping.
* **`void gfx_thick_line(int x0, int y0, int x1, int y1, uint8_t col)`**
  Draws a bold 2-pixel-thick line (ideal for clock hands, graph curves, and emphasis edges).
* **`void gfx_draw_rect(int x, int y, int w, int h, uint8_t col)`**
  Draws a 1-pixel hollow rectangle outline with top-left corner `(x, y)` and size `w × h`.
* **`void gfx_fill_rect(int x, int y, int w, int h, uint8_t col)`**
  Draws a solid filled rectangle of size `w × h` at `(x, y)`.
* **`void gfx_circle(int cx, int cy, int r, uint8_t col)`**
  Draws a 1-pixel circle outline centered at `(cx, cy)` with radius `r` using the midpoint circle algorithm.
* **`void gfx_fill_circle(int cx, int cy, int r, uint8_t col)`**
  Draws a solid filled circle centered at `(cx, cy)` with radius `r`.

### Text Rendering
* **`void gfx_draw_str_5x7(int x, int y, const char *s, uint8_t fg, uint8_t bg, int scale)`**
  Renders null-terminated string `s` at `(x, y)` using the built-in `5×7` bitmap font (`6 × scale` pixels per character advance):
  * **`fg`:** Foreground palette index (`0..15`).
  * **`bg`:** Background palette index (`0..15`), or **`0xFF`** for transparent background.
  * **`scale`:** Integer magnification (`1` = `5×7 px`, `2` = `10×14 px`, etc.).
  * **Supported Glyphs:** Uppercase `A`–`Z` (lowercase `a`–`z` folds automatically to uppercase), digits `0`–`9`, space, and `- : . + ( ) / [ ]`.

---

## 5. Performance Tips for `68030` + Xosera

1. **Minimize `gfx_present_rect()` Area:** Transferring data over the 8-bit Xosera bus is the main bottleneck (`320×240` full-screen blit ≈ `110 ms` at 12 MHz; a `120×120` dirty box ≈ `22 ms`). Track the union of your sprite's previous and current bounding boxes and blit only that region.
2. **Use `gfx_save_background()` + `gfx_restore_rect()`:** Avoid clearing and redrawing the entire screen every frame; restore only the dirty box from `bg_fb`.
3. **Avoid Floating-Point Math:** Use `16-bit` / `32-bit` integer fixed-point arithmetic (`>> 8` or `>> 16`) and lookup tables for trigonometry or curves.
4. **Update Text Sparingly:** Only redraw HUD counters (`FPS`, timestamps, sensor readouts) when their values actually change rather than on every animation frame.
