# xtui — Zero-Allocation Text UI Framework & File Commander

`xtui` is a lightweight, zero-heap-allocation Text User Interface (TUI) library and dual-pane SD card file manager written in C11 and Motorola 68030 assembly for the **rosco_m68k** (`68030` + **Xosera** FPGA video) platform.

## Screen Layout (`80×60` / `106×60` PC CP437)

```text
ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit
╔ / ═══════════════════════════════════╗┌ /fiann.xra ──────────────────────────┐
║[DIR1]                                █│Name: fiann.xra                       │
║[DIR2]                                ░│Path: /                               │
║captain.txt                       1392░│Size: 77328 bytes                     │
║fiann.xra                        77328░│Clus: 0x0000001A                      │
║mouse_demo.bin                   21480░│                                      │
║readme.md                         7036░│Type: Xosera Raw Image (XRAW)         │
║xclock.bin                       34920░│Geom: 320x240, 8-bpp (256-col)        │
║                                      ░│Act : Enter = View Full-Screen        │
╚══════════════════════════════════════╝└──────────────────────────────────────┘
Dir:/ (42) | View:INFO: fiann.xra [INF] | Arrows/Mouse:Nav  Enter:Open
```

* **Active Pane (`╔═══╗`):** Double-line CP437 border highlighted in bright yellow (`XTUI_COL_YELLOW`) with an inverted selection bar and proportional scrollbar (`█` / `░`).
* **Inactive Pane (`┌───┐`):** Single-line CP437 border in cyan (`XTUI_COL_CYAN`).
* **Right Pane Modes:** Switches dynamically between **`[TXT]`** (ASCII text), **`[HEX]`** (8-byte hex + ASCII dump), and **`[INF]`** (live File Properties & header inspection).

## Features

* **Zero-Allocation Shadow Grid (`xtui.c`, `xtui.h`):**
  * Static shadow buffers (`cur_buf` / `prev_buf`) up to `106 × 60` cells with dirty-span diffing so only changed character/attribute runs are transmitted over ANSI (`XANSI`).
  * Selects Xosera Font 2 (`\x1b*`, IBM PC `8 × 8` CP437) for double-line (`╔═══╗`) active frames, single-line (`┌───┐`) inactive frames, and proportional scrollbars (`█` / `░`).
  * Auto-detects `80 × 60` (`640 × 480`) and `106 × 60` (`848 × 480`) Xosera display modes.
* **Dual-Pane SD File Commander (`main.c`):**
  * **Left Pane:** Navigates directories (`..` parent traversal) and lists files with flush-right byte sizes (`MAX_FILES = 256`).
  * **Right Pane (3 View Modes):**
    * **`[TXT]` ASCII Text Viewer:** Handles Unix (`LF`), DOS (`CRLF`), and classic Mac / Atari ST (`CR`) line endings (`16 KB` preview buffer).
    * **`[HEX]` Hex + ASCII Dump:** On-the-fly 8-byte-per-row hex and printable ASCII dump for any file, including `.BIN` executables and `.XRA` images.
    * **`[INF]` Live File Info Panel:** Displays full filename, directory path, byte size, starting FAT cluster, detected file format (`.XRA` resolution/color depth, `.BIN` `_init` load target address, source/text line endings), and a 16-byte header hex dump.
* **Full-Screen `.XRA` Image Viewer:**
  * Pressing `Enter` on an `.XRA` (`XRAW`) image switches Xosera into `320 × 240` or `424 × 240` `8-bpp` (256-color) graphics mode, renders the full-screen image, waits for a keypress, and restores the `XANSI` text UI.
* **Child `.BIN` Execution (`exec_hook.S`):**
  * Loads `.BIN` programs to `0x00040000`, flushes `68030` instruction/data caches (`CACR = 0x0808`), and hooks `EFP_PROG_EXIT` (`0x00000490`) to catch clean `exit()` returns back into `xtui`.
* **Keyboard & Mouse Input:**
  * Supports ANSI cursor/navigation keys (`Up`, `Down`, `PgUp`, `PgDn`, `Home`, `End`, `Tab`, `Enter`, `Esc`) and polls the `kemojo_ikbd` low-RAM mouse mirror (`0x000003F8`–`0x000003FC`) for pointer rendering and click selection.

## Controls

| Key / Input | Action |
| :--- | :--- |
| `Up` / `Down` | Move selection bar in focused pane |
| `PgUp` / `PgDn` | Scroll one page up / down |
| `Home` / `End` | Jump to first / last item |
| `Tab` | Switch focus between left file list and right viewer pane |
| `Enter` | Open directory, preview text/hex file, view `.XRA` image, or run `.BIN` |
| `X` | Execute selected `.BIN` binary directly |
| `H` | Toggle `[HEX]` / `[TXT]` view mode (works on text, `.BIN`, and `.XRA` files) |
| `I` | Toggle `[INF]` live File Properties & header inspection panel |
| `1` / `2` | Reload root directory `/` |
| `Mouse Move / Click` | Move inverted block cursor and select/activate list rows |
| `Q` / `Esc` | Exit `xtui` and restore standard console |

## Building & Uploading

Requires the `m68k-elf-gcc` toolchain, `ROSCO_M68K_DIR`, and `XOSERA_M68K_API` configured in your environment:

```bash
cd software/xtui
make clean && make
```

To upload `xtui.bin` to `memmon` (`0x00080000`) and save to SD card via `rxs`:

```bash
make sd
```

To generate Doxygen HTML and Graphviz SVG call graphs:

```bash
doxygen Doxyfile
```

## File Layout

* `xtui.h` — Public TUI API, color/attribute macros, event types, and virtual list widget definitions.
* `xtui.c` — Shadow buffer renderer, CP437 box-drawing primitives, dirty-span ANSI emitter, and IKBD/keyboard input polling.
* `main.c` — Dual-pane SD Commander application, FAT cluster reader fallback, 3-mode viewer (`[TXT]`/`[HEX]`/`[INF]`), full-screen `.XRA` viewer, and binary loader.
* `exec_hook.S` — `68030` register/stack preservation and `EFP_PROG_EXIT` (`0x00000490`) return trampoline for child `.BIN` execution.
* `Makefile` — Builds `xtui.elf` and `xtui.bin` linked at `0x00080000` (`hugerom_rosco_m68k_program.ld`).
* `Doxyfile` — Doxygen + Graphviz configuration inheriting `../Doxyfile`.
