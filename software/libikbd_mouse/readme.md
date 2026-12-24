# Kemojo IKBD Resident Driver, CH559 USB HID Front-End & Mouse Interface (`rosco_m68k`)

A position-independent, Terminate-and-Stay-Resident (TSR) Atari ST IKBD keyboard, mouse, and 1 Hz RTC `IRQ2` driver (`/ROSCODE1.BIN`) for the **rosco_m68k** (`68000`–`68030`), paired with a **CH559 dual-USB HID Host** serial front-end, a reusable C mouse interface library (`libikbd_mouse`), and a 60 FPS Xosera hardware cursor demo (`mouse_demo`).

## Overview

When booted as `/ROSCODE1.BIN`, `kemojo_ikbd` installs a relocatable resident driver in upper RAM (safely below the Firmware 2.42 XANSI workspace and supervisor stack), configures DS1307 NVRAM boot preferences, and chain-loads `/SHELL.BIN` (or your configured boot binary).

* **Keyboard Support:** Decodes `0xF6`-framed Atari ST IKBD make/break scancodes arriving on XR68C681 DUART Channel B (`115200 bps`, `8N1`) into ASCII and ANSI navigation escape sequences (`Up`, `Down`, `Left`, `Right`, `Home`, `End`, `PageUp`, `PageDown`, `Delete`), queuing them into a 32-byte ring buffer exposed through the firmware console input vectors (`_EFP_CHECKINPUT`, `_EFP_RECVCHAR`, `_EFP_CHECKCHAR`, `_EFP_INPUTCHAR`).
* **Mouse Support:** Parses 3-byte relative IKBD mouse packets (`0xF8`–`0xFB` button header, signed `dx`, signed `dy`), accumulates 16-bit screen coordinates (`mouse_x`, `mouse_y`) and button states (`mouse_btn`), and exposes them in both the shared TSR structure and fixed low-RAM mirror (`0x000003F8`–`0x000003FC`).
* **RTC Heartbeat:** Hooks Level 2 (`IRQ2`) with a chained 100 Hz `IRQ3` cooldown to blink the red DUART status LED at 1 Hz and mirror the tick counter to `0x000003F4`.

---

## Hardware Front-End: CH559 Dual-USB HID Host (`CH559sdccUSBHost`)

A WCH **CH559** (`5V` TTL) dual-USB host microcontroller enumerates standard USB HID Boot-Protocol keyboards and optical mice on its two root USB ports (`P1` and `P2`) and transmits framed IKBD packets at **`115200 8N1`** (`TXD0` `P3.1` -> DUART Channel B `RXDB`):

* **Framed Keyboard Packets (`0xF6` + `scancode`):** Every keyboard make (`0x01`–`0x53`) and break (`scancode | 0x80`) byte is prefixed with `0xF6` (`ST_MSTATE == 3`), preventing mouse delta bytes from ever being misinterpreted as stray keystrokes.
* **Relative Mouse Packets (`0xF8..0xFB` + `dx` + `dy`):**
  * Header byte `0xF8 | st_btns` (`bit 1 = Left`, `bit 0 = Right`).
  * Signed `dx` and `dy` (`+Y` = up, clamped away from `0xF6`–`0xFB` so packet headers remain unique), coalesced at `~30 Hz` with `3×` optical CPI scaling and automatic 12-bit packed X/Y report unpacking.
* **DUART FIFO Overrun Protection (`.flush_oe`):** Any overrun (`OE`) on DUART Channel B flushes all stale bytes from `DUART_RHRB`, clears the error status (`0x40 -> DUART_CRB`), and resets `ST_MSTATE` to `0`.

---

## Supported Navigation & Modifier Keys

| Key | Scancode | Emitted Sequence |
| :--- | :--- | :--- |
| `Up` / `Down` / `Right` / `Left` | `0x48` / `0x50` / `0x4D` / `0x4B` | `\x1b[A` / `\x1b[B` / `\x1b[C` / `\x1b[D` |
| `Home` / `End` | `0x47` / `0x4F` | `\x1b[H` / `\x1b[F` |
| `PageUp` / `PageDown` | `0x49` / `0x51` | `\x1b[5~` / `\x1b[6~` |
| `Delete` | `0x53` | `0x7F` (`DEL`) |
| `LShift` / `RShift` / `Ctrl` / `Alt` / `Caps` | `0x2A` / `0x36` / `0x1D` / `0x38` / `0x3A` | Tracked in `ST_MODS` (`+0x04`) |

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

## Shared TSR State Structure & Low-RAM Mirror

### 1. Dynamic TSR State Block (`tsr_state_area`)
User programs locate the resident driver dynamically by following `_EFP_INPUTCHAR` into upper RAM and scanning forward (`+0x0000`..`+0x0800`) for the `'IKBD'` (`0x494B4244`) magic signature at the start of `tsr_state_area` (`80` bytes total):

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `+0x00` | 4 B | `magic` | `'IKBD'` (`0x494B4244`) signature |
| `+0x04` | 1 B | `mods` | Modifier bitmask (`0`=LShift, `1`=RShift, `2`=Ctrl, `3`=Alt, `4`=Caps) |
| `+0x05` | 1 B | `mstate` | IKBD parser state (`0`=idle, `1`=mouse_dx, `2`=mouse_dy, `3`=kbd_scancode) |
| `+0x06` | 1 B | `mhdr` | Last raw mouse packet header byte (`0xF8`–`0xFB`) |
| `+0x07` | 2 B | `khead` / `ktail` | 32-byte ASCII ring buffer indices (`0..31`) |
| `+0x09` | 2 B | `led_state` / `rearm_cnt` | Red DUART LED state and 100 Hz `IRQ2` cooldown counter |
| `+0x0C` | 4 B | `rtc_cnt` | 32-bit RTC `IRQ2` hit counter (mirrored at `0x000003F4`) |
| `+0x10` | 4 B | `old_vec27` | Saved original 100 Hz timer vector |
| `+0x14` | 2 B | `mouse_x` | `int16_t` accumulated horizontal position |
| `+0x16` | 2 B | `mouse_y` | `int16_t` accumulated vertical position (`+dy` subtracted for screen Y) |
| `+0x18` | 1 B | `mouse_btn` | Button state (`bit 1` = Left, `bit 0` = Right) |
| `+0x1C` | 4 B | `old_trap15` | Saved ROM `TRAP #15` vector (for serial console routing) |
| `+0x20` | 32 B | `kbuf[32]` | Decoded ASCII/ANSI keyboard ring buffer |
| `+0x40` | 12 B | `old_print*` | Saved ROM `_EFP_PRINT`, `_EFP_PRINTLN`, `_EFP_PRINTCHAR` vectors |

### 2. Fixed Low-RAM Mirror (`0x000003F4`–`0x000003FC`)

| Address | Size | Name | Description |
| :--- | :--- | :--- | :--- |
| `0x000003F4` | 32-bit | `RTC_CNT_RAM` | 1 Hz DS1307 SQW `IRQ2` tick counter |
| `0x000003F8` | 16-bit | `MOUSE_X_RAM` | Clamped screen X (`0..639`) |
| `0x000003FA` | 16-bit | `MOUSE_Y_RAM` | Clamped screen Y (`0..479`) |
| `0x000003FC` | 8-bit | `MOUSE_BTN_RAM` | Debounced buttons (`bit 1 = Left`, `bit 0 = Right`) |

---

## Building & Installation

### 1. Build All Components
From the `software/` directory:
```bash
make
```
This builds:
1. `kemojo_ikbd/roscode1.bin` (`kemojo_ikbd.bin`, resident TSR + boot menu chain-loader)
2. `libikbd_mouse/libikbd_mouse.a` (static C library)
3. `mouse_demo/mouse_demo.bin` (Xosera cursor test binary)

### 2. Install on SD Card
1. Copy `kemojo_ikbd/roscode1.bin` to the root of your FAT32 SD card as **`/ROSCODE1.BIN`**.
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
