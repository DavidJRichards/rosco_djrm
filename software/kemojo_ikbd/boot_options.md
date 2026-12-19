# Kemojo IKBD Resident Driver & Boot Manager (`rosco_m68k`)

A Terminate-and-Stay-Resident (TSR) Atari ST IKBD keyboard/mouse driver and intelligent boot manager for **rosco_m68k** systems (**MC68000–MC68030**, Firmware v2.42). Installed at boot as `/ROSCODE1.BIN`, it merges DUART Channel B (115200 bps Kemojo USB-to-Serial keyboard/mouse adapter) with the primary console, exposes real-time mouse state to user programs, manages Xosera display and serial/VGA console routing, and chain-loads your chosen boot binary without triggering a warm-boot vector reset.

---

## Design Philosophy: Graceful Adaptation Across Hardware States

A `rosco_m68k` system can vary widely from boot to boot—different CPUs, expansion RAM sizes, optional Xosera video cards, or missing I2C RTC modules. Rather than hardcoding assumptions, `kemojo_ikbd` probes the environment at startup and degrades gracefully:

1. **Headless & Xosera-Aware Console Routing:**
   * Firmware v2.42 (`hugerom`) initializes Xosera XANSI in ROM before `ROSCODE1.BIN` runs. If the Xosera card is removed—or if you explicitly select **Serial Console (`S`)**—`kemojo_ikbd` checks the firmware's Xosera descriptor (`0x0000117C`).
   * When Xosera is absent, VGA display modes are skipped and output stays safely on DUART Channel A (`115200 bps` serial), even if NVRAM was previously set to VGA.
   * When Xosera is present but **Serial (`S`)** is chosen, the driver saves the ROM's original `_EFP_PRINT*` and `TRAP #15` vectors inside `tsr_state_area` and redirects all Easy68k (`TRAP #15`) and console text output to DUART Channel A. Because the original ROM vectors remain preserved in the TSR, tools like `memmon` (`con vga`) can restore Xosera VGA output on demand at any time.
2. **CPU-Agnostic Binary (`68000` through `68030`):**
   * The resident driver and chain-loader are compiled with `-mcpu=68000`. Cache management (`CACR` instruction cache invalidation) and `VBR` lookups are wrapped in temporary Illegal Instruction (`Vector #4`) trap handlers, allowing the exact same `/ROSCODE1.BIN` binary to run on plain 68000/68010 systems as well as 68020/68030 accelerators.
3. **Dynamic RAM Sizing & Stack Protection:**
   * On startup, `detect_ram_top()` reads the Supervisor Stack Pointer (`SP`) and rounds up to the nearest 64 KB boundary. On 1 MB boards (`0x00100000`), the ~800-byte TSR parks 16 KB below RAM top (`0x000FB000`). On 5 MB expansion boards (`0x00500000`), it reserves a 64 KB guard (`0x004EF000`) so Firmware v2.42's top-of-RAM XANSI buffers and downward-growing program stacks never collide with resident code.
4. **Bus-Fault-Safe DS1307 NVRAM Persistence:**
   * Before touching the I2C bus, `pld1_present()` probes the PLD1 I2C port (`0x00F0004F`) behind a temporary Bus Error (`Vector #2`) handler. If an RTC module is installed and valid (`"RB"` magic + CRC8), saved boot preferences load automatically; if absent or uninitialized, safe factory defaults are used without hanging or faulting.
5. **Warm-Boot Bypass Chain-Loading:**
   * Standard `rosco_m68k` warm resets wipe the System Data Block (`EFP`) and exception vector tables. `kemojo_ikbd` stages the target binary (`/SHELL.BIN`, `/MEMMON.BIN`, or a custom `.BIN`) into `0x00080000` and executes a tiny copy-and-jump trampoline at `tsr_base + 0x800`, keeping all keyboard, mouse, RTC, and serial console hooks alive across program launches.

---

## Interactive Boot Options

At startup, `kemojo_ikbd` presents three timed prompts (2-second timeout each, or press `Enter` to accept immediately). When **Remember Choice (`auto_save`)** is enabled, any change made at boot is automatically written back to DS1307 NVRAM.

### 1. Xosera Display Mode (`vid_mode`)
* **`[0]` Skip Xosera Init:** Leaves Xosera uninitialized (ideal for pure serial sessions).
* **`[1]` 80×30:** 640×480 (4:3) with standard 8×16 ROM font.
* **`[2]` 106×30:** 848×480 (Widescreen) with standard 8×16 ROM font *(default)*.
* **`[3]` 80×60:** 640×480 (4:3) with compact 8×8 Atari ST font.
* **`[4]` 106×60:** 848×480 (Widescreen) with compact 8×8 Atari ST font.

### 2. Console Output Routing (`con_mode`)
* **`[A]` Auto:** Uses Xosera VGA if hardware is detected, otherwise routes output to DUART Channel A serial *(default)*.
* **`[V]` VGA:** Forces Xosera VGA console (safely falls back to Serial if Xosera hardware is absent).
* **`[S]` Serial:** Forces all console text output (`_EFP_PRINT*` and Easy68k `TRAP #15` print tasks) to DUART Channel A (`115200 bps`) even when a Xosera card is installed—leaving the VGA screen completely free for graphics programs and debugging.

### 3. Boot Target (`boot_sel`)
* **`[S]` Shell:** Launches `/SHELL.BIN` *(default)*.
* **`[M]` Memmon:** Launches `/MEMMON.BIN`.
* **`[C]` Custom:** Launches the custom binary path stored in NVRAM (e.g., `/EXPTEST.BIN` or `/MOUSE_DEMO.BIN`).

*(All NVRAM settings can also be inspected or modified anytime from `memmon` using `bootcfg mode <0-4> | con <A|V|S> | boot <S|M|C> | file </NAME.BIN> | auto <0|1> | reset`.)*

---

## Directory Layout

```text
software/
├── Makefile                  # Top-level build (tsr, lib, demo)
├── kemojo_ikbd/              # Resident TSR & boot manager (/ROSCODE1.BIN)
│   ├── Makefile
│   ├── kmain.c
│   ├── ikbd_tsr_resident.S
│   ├── boot_nvram.c / .h
│   ├── rosco_i2c.c / .h
│   └── rosco_delay.c / .h
├── libikbd_mouse/            # Reusable C mouse interface library (libikbd_mouse.a)
│   ├── Makefile
│   ├── include/ikbd_mouse.h
│   └── src/ikbd_mouse.c
├── mouse_demo/               # 320x240 4bpp Xosera cursor & pixel drawing demo
│   ├── Makefile
│   ├── main.c
│   └── xclock_gfx.c / .h     # Symlinked from ../xclock/
└── memmon/                   # Monitor/debugger with `con` & `bootcfg` integration
```

---

## Technical Specification

### 1. DS1307 NVRAM Layout (`0x08`–`0x1F`, 24 Bytes)

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0x00`–`0x01` | 2 B | `magic` | `'R'`, `'B'` signature |
| `0x02` | 1 B | `vid_mode` | `'0'`..`'4'` Xosera text mode |
| `0x03` | 1 B | `boot_sel` | `'S'` (Shell), `'M'` (Memmon), `'C'` (Custom) |
| `0x04` | 1 B | `auto_save` | `1` = save interactive boot choices, `0` = locked |
| `0x05` | 1 B | `con_mode` | `'A'` (Auto), `'V'` (VGA), `'S'` (Serial) |
| `0x06`–`0x16` | 17 B | `custom_bin` | Null-terminated custom boot path (up to 16 chars) |
| `0x17` | 1 B | `crc8` | CRC-8 checksum (`poly 0x07`, `init 0x5A`) over bytes `0x00..0x16` |

### 2. Resident `tsr_state_area` Layout (80 Bytes)

Located dynamically by following `_EFP_INPUTCHAR` into upper RAM and scanning forward for `'IKBD'` (`0x494B4244`):

| Offset | Symbol | Size | Description |
| :--- | :--- | :--- | :--- |
| `+0x00` | `ST_MAGIC` | 4 B | `'IKBD'` (`0x494B4244`) signature |
| `+0x04` | `ST_MODS` | 1 B | Modifier bitmask (`0`=LShift, `1`=RShift, `2`=Ctrl, `3`=Alt, `4`=Caps) |
| `+0x05` | `ST_MSTATE` | 1 B | IKBD mouse packet parser state (`0`=idle, `1`=dx, `2`=dy) |
| `+0x06` | `ST_MHDR` | 1 B | Last raw mouse header byte (`0xF8`–`0xFB`) |
| `+0x07` | `ST_KHEAD` | 1 B | Keyboard FIFO head index (`0..31`) |
| `+0x08` | `ST_KTAIL` | 1 B | Keyboard FIFO tail index (`0..31`) |
| `+0x09` | `ST_LED_STATE` | 1 B | Red DUART status LED state (`0`=OFF, `1`=ON) |
| `+0x0A` | `ST_REARM_CNT` | 1 B | 100 Hz cooldown ticks remaining before IRQ2 re-arm |
| `+0x0C` | `ST_RTC_CNT` | 4 B | 32-bit RTC IRQ2 tick counter (mirrored at `0x000003F4`) |
| `+0x10` | `ST_OLD_VEC27` | 4 B | Saved original ROM 100 Hz timer vector |
| `+0x14` | `ST_MOUSE_X` | 2 B | `int16_t` accumulated mouse X coordinate |
| `+0x16` | `ST_MOUSE_Y` | 2 B | `int16_t` accumulated mouse Y coordinate (`+dy` subtracted for screen Y) |
| `+0x18` | `ST_MOUSE_BTN` | 1 B | Mouse buttons (`bit 1` = Left, `bit 0` = Right) |
| `+0x20` | `ST_KBUF` | 32 B | Decoded ASCII / ANSI escape sequence ring buffer |
| `+0x40` | `ST_OLD_PRINT` | 4 B | Saved ROM `_EFP_PRINT` vector (when Serial mode active) |
| `+0x44` | `ST_OLD_PRINTLN` | 4 B | Saved ROM `_EFP_PRINTLN` vector |
| `+0x48` | `ST_OLD_PRINTCHAR` | 4 B | Saved ROM `_EFP_PRINTCHAR` vector |
| `+0x4C` | `ST_OLD_TRAP15` | 4 B | Saved ROM `TRAP #15` (`0x000000BC`) vector |

---

## License

MIT License — compatible with `rosco_m68k` software examples.
