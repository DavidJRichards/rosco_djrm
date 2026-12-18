# Kemojo IKBD Resident Driver & Mouse Interface (`rosco_m68k`)

A position-independent, Terminate-and-Stay-Resident (TSR) Atari ST IKBD keyboard and mouse driver for the **rosco_m68k** (68000–68030), paired with a reusable C mouse interface library (`libikbd_mouse`) and a 60 FPS Xosera hardware cursor demo (`mouse_demo`).

## Overview

When booted as `/ROSCODE1.BIN`, `kemojo_ikbd` installs a ~730-byte resident driver in upper RAM (safely below the Firmware 2.42 XANSI workspace and supervisor stack) and chain-loads `/SHELL.BIN` (or your configured boot binary).

* **Keyboard Support:** Decodes Atari ST IKBD make/break scancodes arriving on XR68C681 DUART Channel B (115200 bps, 8N1) into ASCII and ANSI arrow escape sequences (`ESC [ A..D`), queuing them into a 32-byte ring buffer exposed through the firmware console input vectors (`_EFP_CHECKINPUT`, `_EFP_RECVCHAR`, `_EFP_CHECKCHAR`, `_EFP_INPUTCHAR`).
* **Mouse Support:** Parses 3-byte relative IKBD mouse packets (`0xF8`–`0xFB` button header, signed `dx`, signed `dy`), accumulates 16-bit screen coordinates (`mouse_x`, `mouse_y`) and button states (`mouse_btn`), and exposes them in a shared memory structure for user applications.
* **RTC Heartbeat:** Hooks Level 2 (`IRQ2`) with a chained 100 Hz `IRQ3` cooldown to blink the red DUART status LED at 1 Hz and mirror the tick counter to `0x000003F4`.

---

## Directory Layout

```text
software/
├── Makefile                  # Top-level build (tsr, lib, demo)
├── kemojo_ikbd/              # Resident TSR & chain-loader (/ROSCODE1.BIN)
│   ├── Makefile
│   ├── kmain.c
│   ├── ikbd_tsr_resident.S
│   ├── boot_nvram.c / .h
│   └── rosco_delay.c / .h
├── libikbd_mouse/            # Reusable C mouse interface library
│   ├── Makefile              # Builds libikbd_mouse.a
│   ├── include/
│   │   └── ikbd_mouse.h
│   └── src/
│       └── ikbd_mouse.c
└── mouse_demo/               # 320x240 4bpp Xosera cursor & block-stamping demo
    ├── Makefile
    ├── main.c
    └── xclock_gfx.c / .h     # Symlinked from ../xclock/
```

---

## Shared TSR State Structure

User programs locate the resident driver dynamically by following `_EFP_INPUTCHAR` into upper RAM and scanning forward for the `'IKBD'` (`0x494B4244`) magic signature at the start of `tsr_state_area` (64 bytes total):

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `+0x00` | 4 B | `magic` | `'IKBD'` (`0x494B4244`) signature |
| `+0x04` | 1 B | `mods` | Modifier bitmask (`0`=LShift, `1`=RShift, `2`=Ctrl, `3`=Alt, `4`=Caps) |
| `+0x05` | 1 B | `mstate` | IKBD mouse parser state (`0`=idle, `1`=dx, `2`=dy) |
| `+0x06` | 1 B | `mhdr` | Last raw mouse packet header byte (`0xF8`–`0xFB`) |
| `+0x07` | 2 B | `khead` / `ktail` | 32-byte ASCII ring buffer indices (`0..31`) |
| `+0x09` | 2 B | `led_state` / `rearm_cnt` | Red DUART LED state and 100 Hz IRQ2 cooldown counter |
| `+0x0C` | 4 B | `rtc_cnt` | 32-bit RTC IRQ2 hit counter (mirrored at `0x000003F4`) |
| `+0x10` | 4 B | `old_vec27` | Saved original 100 Hz timer vector |
| `+0x14` | 2 B | `mouse_x` | `int16_t` accumulated horizontal position |
| `+0x16` | 2 B | `mouse_y` | `int16_t` accumulated vertical position (`+dy` subtracted for screen Y) |
| `+0x18` | 1 B | `mouse_btn` | Button state (`bit 1` = Left, `bit 0` = Right) |
| `+0x20` | 32 B | `kbuf[32]` | Decoded ASCII/ANSI keyboard ring buffer |

---

## Building & Installation

### 1. Build All Components
From the `software/` directory:
```bash
make
```
This builds:
1. `kemojo_ikbd/kemojo_ikbd.bin` (resident TSR + chain-loader)
2. `libikbd_mouse/libikbd_mouse.a` (static C library)
3. `mouse_demo/mouse_demo.bin` (Xosera cursor test binary)

### 2. Install on SD Card
1. Copy `kemojo_ikbd/kemojo_ikbd.bin` to the root of your SD card as **`/ROSCODE1.BIN`**.
2. Copy `mouse_demo/mouse_demo.bin` to your SD card (or upload over serial via Kermit).
3. Reset the board. At boot, the loader prints the installed TSR address (e.g., `Installed TSR at: 0x004EF000`) and chain-loads `/SHELL.BIN`.

---

## Using `libikbd_mouse` in Applications

Link against `libikbd_mouse.a` and include `ikbd_mouse.h`:

```c
#include "ikbd_mouse.h"

mouse_t mouse;
if (!mouse_init(&mouse, 320, 240)) {
    /* IKBD TSR not resident */
}

while (running) {
    mouse_update(&mouse); /* Polls DUART Channel B, clamps X/Y, updates button edges */

    if (mouse_pressed(&mouse, MOUSE_BTN_LEFT)) {
        /* Handle single left-click edge at (mouse.x, mouse.y) */
    }
    if (mouse_down(&mouse, MOUSE_BTN_RIGHT)) {
        /* Handle right-button held */
    }
}
```

### API Summary
* `bool mouse_init(mouse_t *m, int16_t screen_w, int16_t screen_h)` — Locates the `'IKBD'` TSR in RAM, sets clamping bounds (`0..screen_w-1`, `0..screen_h-1`), and centers the cursor.
* `void mouse_update(mouse_t *m)` — Drains incoming serial bytes via `mcCheckchar()`, clamps coordinates, and updates `buttons` / `prev_buttons`.
* `void mouse_set_pos(mouse_t *m, int16_t x, int16_t y)` — Moves the cursor explicitly and syncs the TSR accumulators.
* `mouse_down(m, btn)` / `mouse_pressed(m, btn)` / `mouse_released(m, btn)` — Inline helpers for `MOUSE_BTN_LEFT` and `MOUSE_BTN_RIGHT`.

---

## `mouse_demo` Controls

* **Move Mouse:** Glides an 8×8 pointer across the 320×240 4bpp Xosera display using dirty-rectangle background save/restore (`gfx_save_rect` / `gfx_restore_rect`).
* **Left-Click (Hold/Drag):** Stamps 8×8 green blocks onto the background layer.
* **Right-Click:** Clears the canvas back to the initial screen.
* **`Q` Key:** Exits cleanly and restores the Xosera text console.
