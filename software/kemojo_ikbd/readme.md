# Kemojo IKBD Resident Driver (TSR) for `rosco_m68k`

A Terminate-and-Stay-Resident (TSR) driver for **rosco_m68k** systems (**MC68000, MC68010, MC68020, and MC68030**, tested on Firmware v2.42) that connects a **Kemojo USB-to-Serial Keyboard & Mouse interface** to DUART Channel B at **115200 bps**, merges its keyboard input seamlessly with the primary serial console (Channel A), and exposes real-time mouse coordinates and button states to user applications.

Once installed at boot, both the primary serial terminal and the Kemojo keyboard work simultaneously across `sdfat_menu`, EhBASIC, and standalone `rosco_m68k` binaries.

> **Boot Manager & Display/Console Options:** For details on interactive boot selection, Xosera display modes, serial/VGA console routing, and DS1307 NVRAM persistence, see **[Boot Options & Hardware Adaptation](BOOT_OPTIONS.md)**.

---

## Features

* **Universal `m68k` CPU Compatibility:** Compiled for `68000` with a runtime vector-trapped instruction cache flush (`CACR`) so the exact same binary runs on plain 68000/68010 boards as well as 68020/68030 boards.
* **Dual-Input Console Merging:** Accepts keystrokes interchangeably from DUART Channel A (serial terminal) and DUART Channel B (Kemojo keyboard).
* **Shared Mouse Coordinate & Button Tracking:** Parses 3-byte relative IKBD mouse packets (`0xF8`–`0xFB` header, signed `dx`, signed `dy`), accumulates 16-bit `(X, Y)` screen coordinates and button states inside `tsr_state_area`, and exposes them to C programs via `libikbd_mouse`.
* **Full Firmware v2.42 & Legacy Support:** Hooks both the FW 2.42 character device vectors (`_EFP_INPUTCHAR` / `_EFP_CHECKCHAR`) and legacy ROM vectors (`_EFP_RECVCHAR` / `_EFP_CHECKINPUT`).
* **Atari ST IKBD Protocol & ANSI Arrow Decoding:** Translates make/break scancodes with full **Left/Right Shift**, **Caps Lock**, **Control (`Ctrl+A`–`Ctrl+Z`)**, and **Alt** state tracking, plus **Up/Down/Left/Right arrow keys** mapped to standard 3-byte ANSI escape sequences (`ESC [ A`–`D`).
* **Self-Contained High-RAM TSR:** Relocates a compact, pure position-independent assembly driver to protected upper RAM (safely below Firmware v2.42 XANSI buffers and the supervisor stack).
* **Warm-Boot Bypass Chain-Loader:** Loads your target binary directly from the SD card via a high-RAM trampoline so the firmware never executes a warm boot that would reset the System Data Block (`EFP`) vectors.

---

## Hardware Setup

1. **Serial Port:** Connect the Kemojo adapter to **DUART Channel B** (the second serial header on the `rosco_m68k` XR68C681 DUART).
2. **Wiring & Logic Levels:**
   * Kemojo **TX** $\rightarrow$ `rosco_m68k` **RXB**
   * Kemojo **GND** $\rightarrow$ `rosco_m68k` **GND**
   * **5V TTL** logic levels (do not connect RS-232 $\pm 12\text{V}$ levels directly without a level shifter).
3. **Baud Rate:** Configure the Kemojo interface for **115200 bps, 8N1**.

---

## Building from Source

### Prerequisites
* `rosco_m68k` GCC toolchain (`m68k-elf-gcc`)
* `rosco_m68k` SDK libraries (`libsdfat`, `libmachine`, `libprintf`, `libcstdlib`)

### Project Files
* `kmain.c` — Upper-RAM TSR installer, CPU-safe cache flush, boot options handler, and SD chain-loader.
* `ikbd_tsr_resident.S` — Position-independent 68000 assembly driver, IKBD keyboard/mouse state machine, keymaps, RTC LED heartbeat, serial output hooks, and 32-byte ASCII ring buffer.
* `boot_nvram.c` / `boot_nvram.h` — DS1307 RTC NVRAM configuration loader/saver (see [`BOOT_OPTIONS.md`](BOOT_OPTIONS.md)).
* `Makefile` — Build script configured with `CPU=68000` and `EXTRA_LIBS=-lsdfat`.
* `../libikbd_mouse/` — Reusable C client library (`libikbd_mouse.a`) for reading mouse coordinates and button edges from user programs (see [`../libikbd_mouse/README.md`](../libikbd_mouse/README.md)).
* `../mouse_demo/` — 320×240 4bpp Xosera cursor and block-stamping verification demo.

### Compile
```bash
make clean && make
```
This produces `kemojo_ikbd.bin` (or run make from the parent software/ directory to build the TSR, `libikbd_mouse.a`, and `mouse_demo.bin` together).

---
## Installation & Usage (Auto-Boot Setup)

Because `rosco_m68k` firmware resets the `EFP` vector table during a warm boot, the TSR is designed to run first at boot and chain-load your SD card shell or monitor directly:

1. **Prepare your SD Card:**
   * Rename your existing boot shell binary (`sdfat_menu.bin` / `ROSCODE1.BIN`) on the root of the SD card to **`SHELL.BIN`**.
   * Copy the compiled **`kemojo_ikbd.bin`** to the root of the SD card and rename it to **`ROSCODE1.BIN`**.
2. **Boot the System:**
   * Power on or press Reset on your `rosco_m68k`.
   * The ROM bootloader loads `ROSCODE1.BIN`, installs the TSR in protected upper RAM (`0x004EF000` on 5 MB boards, `0x000FB000` on 1 MB boards), hooks the console vectors, applies your [boot options](BOOT_OPTIONS.md), and automatically launches your chosen binary.
3. **Use Both Keyboards & Mouse:**
   * Navigate the SD Card Menu, drop to the `/>` shell prompt, or launch EhBASIC and other programs—typing on either your serial terminal or Kemojo keyboard works out of the box, while mouse-aware applications can read live cursor data via `libikbd_mouse`.

*(Note: Running the installer binary a second time while already resident safely detects the `'IKBD'` signature in upper RAM and skips duplicate installation before chain-loading.)*

---

## Technical Specification

### 1. Memory Map

| Address Range (5 MB Board) | Size | Purpose |
| :--- | :--- | :--- |
| `0x00000000` – `0x000004FF` | 1.25 KB | `m68k` Exception Vectors & System Data Block (`EFP` pointers) |
| `0x00028000` / `0x00040000` | Variable | Standard program load area (`_LOAD_ADDRESS` for `/SHELL.BIN`) |
| `0x00080000` | ~33 KB | Temporary staging buffer used during SD binary read |
| `0x004EF000` – `0x004EF34F` | ~848 B | **Resident IKBD TSR (`tsr_blob_start` .. `tsr_blob_end`)** |
| `0x004EF800` – `0x004EF843` | 68 B | Temporary copy-and-jump trampoline for binary launch |
| `0x004F0000` – `0x00500000` | 64 KB | Guard region for Firmware v2.42 XANSI buffers & supervisor stack |

*Top-of-RAM detection dynamically reads the initial Supervisor Stack Pointer (`SP`) and rounds up to the nearest 64 KB boundary (`(SP + 0xFFFF) & ~0xFFFF`), reserving a 64 KB guard on >1 MB expansion boards (`16 KB` on 1 MB boards) plus 4 KB for the TSR block.*

### 2. XR68C681 DUART Channel B Configuration

Channel B is initialized independently of Channel A (preserving the firmware's shared `ACR` baud generator configuration):

* **Base Address:** `0x00F00001` (odd-byte mapped)
* **Baud Rate:** `115200 bps` (`CSRB = 0x88` with XR68C681 Rx/Tx extend bits enabled via `CRB = 0x80` and `CRB = 0xA0`)
* **Framing:** `8N1`, normal mode, no hardware flow control (`MR1B = 0x13`, `MR2B = 0x07`)
* **Polling Registers:**
  * Channel A Status / Data: `DUART_SRA` (`0x00F00003`), `DUART_RHRA` (`0x00F00007`), `DUART_TBA` (`0x00F00007`)
  * Channel B Status / Data: `DUART_SRB` (`0x00F00013`), `DUART_RHRB` (`0x00F00017`)


---

### 3. IKBD Protocol State Machine & Shared State Block

Incoming bytes on `DUART_RHRB` are parsed on every `CHECKINPUT` or `RECVCHAR` call (with Channel B overrun recovery that resets `ST_MSTATE` on UART FIFO overflow):

* **Mouse Packets (3 Bytes):**
  * **Byte 1 (`0xF8`–`0xFB`):** Relative mouse header (`0xF8 | buttons`, `bit 1` = Left, `bit 0` = Right) stored to `ST_MOUSE_BTN`.
  * **Byte 2 (`int8_t`):** Signed X delta (`dx`) added to `ST_MOUSE_X`.
  * **Byte 3 (`int8_t`):** Signed Y delta (`dy`) subtracted from `ST_MOUSE_Y` (converting upward-positive adapter deltas to downward-positive screen coordinates).
* **Keyboard Events (1 Byte):**
  * **Make (Key Down):** Bit 7 = `0` (`0x01`–`0x50`).
  * **Break (Key Up):** Bit 7 = `1` (`scancode | 0x80`).
  * **Tracked Modifiers:** `0x2A` (Left Shift), `0x36` (Right Shift), `0x1D` (Control), `0x38` (Alt), `0x3A` (Caps Lock toggle).
  * **ANSI Arrow Keys:**
    * **Up (`0x48`):** `ESC [ A` (`0x1B, 0x5B, 0x41`)
    * **Down (`0x50`):** `ESC [ B` (`0x1B, 0x5B, 0x42`)
    * **Right (`0x4D`):** `ESC [ C` (`0x1B, 0x5B, 0x43`)
    * **Left (`0x4B`):** `ESC [ D` (`0x1B, 0x5B, 0x44`)
  * **Output Queue:** Translated ASCII characters and multi-byte escape sequences are pushed into a 32-byte circular FIFO (`ST_KBUF`) inside `tsr_state_area`.

#### `tsr_state_area` Layout (80 Bytes, Located via `_EFP_INPUTCHAR` + `'IKBD'` Scan)

| Offset | Symbol | Size | Description |
| :--- | :--- | :--- | :--- |
| `+0x00` | `ST_MAGIC` | 4 B | `'IKBD'` (`0x494B4244`) signature |
| `+0x04` | `ST_MODS` | 1 B | Modifier keys bitmask |
| `+0x05` | `ST_MSTATE` | 1 B | IKBD mouse parser state (`0`=idle, `1`=dx, `2`=dy) |
| `+0x06` | `ST_MHDR` | 1 B | Last raw mouse packet header (`0xF8`–`0xFB`) |
| `+0x07` | `ST_KHEAD` | 1 B | Ring buffer head index (`0..31`) |
| `+0x08` | `ST_KTAIL` | 1 B | Ring buffer tail index (`0..31`) |
| `+0x09` | `ST_LED_STATE` | 1 B | Red DUART LED state (`0`=OFF, `1`=ON) |
| `+0x0A` | `ST_REARM_CNT` | 1 B | 100 Hz cooldown ticks remaining before IRQ2 re-arm |
| `+0x0C` | `ST_RTC_CNT` | 4 B | 32-bit RTC IRQ2 hit counter (mirrored at `0x000003F4`) |
| `+0x10` | `ST_OLD_VEC27` | 4 B | Saved original ROM 100 Hz timer vector |
| `+0x14` | `ST_MOUSE_X` | 2 B | `int16_t` accumulated mouse X coordinate |
| `+0x16` | `ST_MOUSE_Y` | 2 B | `int16_t` accumulated mouse Y coordinate |
| `+0x18` | `ST_MOUSE_BTN` | 1 B | Mouse buttons (`bit 1` = Left, `bit 0` = Right) |
| `+0x20` | `ST_KBUF` | 32 B | Decoded ASCII / ANSI escape sequence ring buffer |
| `+0x40` | `ST_OLD_PRINT` | 4 B | Saved ROM `_EFP_PRINT` vector (when Serial console active) |
| `+0x44` | `ST_OLD_PRINTLN` | 4 B | Saved ROM `_EFP_PRINTLN` vector |
| `+0x48` | `ST_OLD_PRINTCHAR` | 4 B | Saved ROM `_EFP_PRINTCHAR` vector |
| `+0x4C` | `ST_OLD_TRAP15` | 4 B | Saved ROM `TRAP #15` (`0x000000BC`) vector |

### 4. Firmware EFP Vector Hooks

During installation, the loader patches four System Data Block input vectors to point to the relocated entry points in upper RAM (and optionally hooks `_EFP_PRINT*` + `TRAP #15` when Serial console mode is active—see [`BOOT_OPTIONS.md`](BOOT_OPTIONS.md)):

| Vector Symbol | Role | Target Handler |
| :--- | :--- | :--- |
| `_EFP_CHECKINPUT` | Legacy non-blocking input poll | `tsr_efp_checkinput` |
| `_EFP_RECVCHAR` | Legacy blocking character read | `tsr_efp_recvchar` |
| `_EFP_CHECKCHAR` | FW 2.42 active device input poll | `tsr_efp_checkinput` |
| `_EFP_INPUTCHAR` | FW 2.42 active device character read | `tsr_efp_recvchar` |

Both input handlers preserve registers `D1–D3/A0–A1` and return zero-extended 32-bit values in `D0.L` (`0`/`1` for status checks, `0x000000XX` ASCII character for reads).

---

## License

MIT License — compatible with `rosco_m68k` software examples.