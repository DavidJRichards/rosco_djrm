# xtui — Zero-Allocation Text UI Framework, File Commander, Editor & Kermit Transfer

`xtui` is a lightweight, zero-heap-allocation Text User Interface (TUI) library, dual-pane SD card file manager, full-screen text editor, and E-Kermit serial transfer client written in C11 and Motorola 68030 assembly for the **rosco_m68k** (`68030` + **Xosera** FPGA video) platform.

## Screen Layout (`80×30` / `80×60` / `106×30` / `106×60`)

```text
Copy Move Del Ren KDir New Edit Get Send View Hex Info !Sh Quit (yellow hotkey characters on cyan bar)
╔ / ═══════════════════════════════════╗┌ /docs ───────────────────────────────┐
║[docs]                                █│[..]                                  │
║captain.txt                       1392░│notes.txt                          420│
║fiann.xra                        77328░│todo.md                            185│
║mouse_demo.bin                   21480░│                                      │
║readme.md                         7036░│                                      │
║xclock.bin                       34920░│                                      │
╚══════════════════════════════════════╝└──────────────────────────────────────┘
L:/ (14) | R:/ (14) | Tab:Pane Ent:Open X:Run (or V:Dir H:Hex I:Info in viewer modes)
```

* **Active Pane (`╔═══╗`):** Double-line custom box border highlighted in bright yellow (`XTUI_COL_YELLOW`) with an inverted selection bar and proportional scrollbar (`█` / `░`).
* **Inactive Pane (`┌───┐`):** Single-line custom box border in cyan (`XTUI_COL_CYAN`).
* **Right Pane Modes:** Switches between **`[DIR]`** (second directory browser for interactive Copy/Move destinations), **`[TXT]`** (ASCII text viewer), **`[HEX]`** (8-byte hex + ASCII dump), and **`[INF]`** (live File Properties & RTC timestamp inspection).

## Features

* **Zero-Allocation Shadow Grid & Custom Glyphs (`xtui.c`, `xtui.h`):**
  * Static shadow buffers (`cur_buf` / `prev_buf`) up to `106 × 60` cells with dirty-span diffing so only changed character/attribute runs are transmitted over ANSI (`XANSI`).
  * Uploads `14` custom box-drawing and scrollbar glyphs (`0xF0`–`0xFD`) into Xosera `XR_TILE_ADDR` for both `8 × 16` (`30`-row) and `8 × 8` (`60`-row) font banks, preserving the boot display mode and restoring original font bitmaps on exit.
  * Auto-detects `80` vs. `106` columns (`640 × 480` vs. `848 × 480`) and `30` vs. `60` rows.
* **Dual-Pane SD File Commander (`main.c`):**
  * **Dual-Directory Navigation:** Browse independent directories in both panes (`[V]` toggles the right pane between `[DIR]` and file viewer modes).
  * **File Management:** Copy (`[C]`) and Move (`[M]`) files directly from the active pane into the opposite pane's directory with overwrite confirmation, Delete (`[D]`) files with `[Yes / No]` confirmation, Rename (`[R]`) files, create folders (`[K]`), and create new empty files (`[N]`).
  * **3-Mode File Viewer:**
    * **`[TXT]` ASCII Text Viewer:** Handles Unix (`LF`), DOS (`CRLF`), and classic Mac / Atari ST (`CR`) line endings (`16 KB` preview buffer).
    * **`[HEX]` Hex + ASCII Dump:** On-the-fly 8-byte-per-row hex and printable ASCII dump for any file, including `.BIN` executables and `.XRA` images.
    * **`[INF]` Live File Info Panel:** Displays full filename, directory path, FAT `YYYY-MM-DD HH:MM:SS` modification timestamp, byte size, starting cluster, detected file format (`.XRA` resolution/color depth, `.BIN` `_init` load target address, source/text line endings), and a 16-byte header hex dump.
* **Built-In Full-Screen Text Editor (`xtui_edit.c`, `xtui_edit.h`):**
  * Edits text/source files up to `16 KB` (`XTUI_EDIT_MAX_BYTES`) in a full-width editor view (`[E]`), preserving original `CRLF` vs. `LF` line endings on save.
* **E-Kermit Serial File Transfer (`xtui_kermit.c`, `xtui_kermit.h`):**
  * Receive (`[G]`) files over DUART Channel A (`115200 8N1`) directly into the active pane's current directory (up to `256 KB`), or send (`[S]`) the selected file back to the host (`C-Kermit`), with `Esc` abort support via IKBD Channel B.
* **Full-Screen `.XRA` Image Viewer & `.BIN` Runner (`main.c`, `exec_hook.S`):**
  * Pressing `Enter` on an `.XRA` (`XRAW`) image switches Xosera into `320 × 240` or `424 × 240` `8-bpp` (256-color) graphics mode, renders the image full-screen, and restores `XANSI` on keypress.
  * Pressing `Enter` or `[X]` on a `.BIN` executable loads it to `0x00040000`, flushes `68030` instruction/data caches (`CACR = 0x0808`), and hooks `EFP_PROG_EXIT` (`0x00000490`) to catch clean `exit()` returns back into `xtui`.
* **Integrated Hardware Monitor Shell (`[!]` via `software/common/mon/`):**
  * Pressing `!` drops cleanly out of the TUI into the interactive `xtui> ` hardware and `68030` monitor (`dis`, `asm`, `rb`/`wb`, `db`, `i2cscan`, `rtc`, `temp`, `bootcfg`, `partest`, `reg`, `bp`, `sym`), returning to the dual-pane file commander on `q`.

## Commander Controls

| Key / Input | Action |
| :--- | :--- |
| `Up` / `Down` | Move selection bar in focused pane |
| `PgUp` / `PgDn` | Scroll one page up / down |
| `Home` / `End` | Jump to first / last item |
| `Tab` | Switch focus between left and right panes |
| `Enter` | Open directory, preview file, view `.XRA` image, or run `.BIN` |
| `C` | Copy selected file to opposite pane's current directory (`[DIR]` mode) |
| `M` | Move selected file to opposite pane's current directory (`[DIR]` mode) |
| `D` | Delete selected file (with `[Yes / No]` confirmation) |
| `R` | Rename selected file in current directory |
| `K` | Create new directory in current pane |
| `N` | Create new empty file in current pane (auto-selects new file) |
| `E` | Open selected text/source file in the full-screen `16 KB` text editor |
| `G` | Receive a file via E-Kermit (`115200 8N1`) into active pane's directory |
| `S` | Send selected file via E-Kermit (`115200 8N1`) to host (`Esc` to abort) |
| `V` | Toggle right pane between `[DIR]` dual-pane browser and file viewer |
| `H` | Toggle `[HEX]` / `[TXT]` view mode (works on text, `.BIN`, and `.XRA` files) |
| `I` | Toggle `[INF]` live File Properties, RTC timestamp & header inspection |
| `X` | Execute selected `.BIN` binary directly |
| `!` | Drop into interactive `xtui> ` hardware & `68030` monitor shell (`q` returns to TUI) |
| `Mouse Move / Click` | Move inverted block cursor and select/activate list rows or dialogs |
| `Q` / `Esc` | Exit `xtui` and restore original console mode |

## Text Editor Controls (`[E]`)

| Key | Action |
| :--- | :--- |
| `Up` / `Down` / `Left` / `Right` | Move cursor by line or character |
| `Home` / `End` | Jump to start / end of current line |
| `PgUp` / `PgDn` | Scroll one screen page up / down |
| `Enter` | Insert newline (`\n`) |
| `Tab` | Insert 4 spaces |
| `Backspace` (`0x08` / `0x7F`) | Delete character before cursor (joins lines at column 1) |
| `Printable ASCII` | Insert character at cursor |
| `Ctrl+S` | Save buffer immediately to SD card (`[Saved]`) |
| `Esc` | Exit editor (prompts `[Yes / No]` to save if `[MODIFIED]`) |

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
ROM Target 
```make rom```

:Builds xtui_rom.bin (XTUI_R.BIN) linked at 0x00E70000 (256 KB Flash ROM slot, "XTUI" magic) for programming via FLASHMEM.BIN ([2]) and cold-booting via ROSCODE1.BIN ([X]).

To generate Doxygen HTML and Graphviz SVG call graphs:

```bash
doxygen Doxyfile
```

## File Layout

* `xtui.h` — Public TUI API, color/attribute macros, event types, virtual list widget, modal dialog (`message`, `confirm`, `input`) definitions, and staging buffer constants (`XTUI_STAGE_ADDR` / `XTUI_STAGE_MAX_BYTES`).
* `xtui.c` — Shadow buffer renderer, custom `8 × 16` / `8 × 8` CP437 box-drawing glyph installer, dirty-span ANSI emitter, modal dialogs, and IKBD/keyboard polling.
* `xtui_edit.h` / `xtui_edit.c` — Full-screen `16 KB` text editor with horizontal/vertical scrolling, `CRLF`/`LF` preservation, and save prompts.
* `xtui_kermit.h` / `xtui_kermit.c` — Bidirectional E-Kermit serial file transfer (`[G]` Get / `[S]` Send) over DUART Channel A (`115200 8N1`) with cluster-read fallback for short extensions and `cmd_rx()` shell bridge.
* `main.c` — Dual-pane SD Commander, file Copy/Move/Delete/Rename/MkDir/New File operations, 3-mode file viewer (`[TXT]`/`[HEX]`/`[INF]`), full-screen `.XRA` viewer, `[!]Sh` monitor shell host, and binary loader.
* `exec_hook.S` — `68030` instruction/data cache flush (`CACR | 0x0808`) and binary jump trampoline (`launch_and_return`).
* `../common/mem_map.h` — Shared C and GNU-assembler memory map constants (`ROSCO_STAGE_ADDR = 0x00100000`, `ROSCO_STAGE_MAX_BYTES = 0x00080000`).
* `../common/mon/mon_cmd.h` / `../common/mon/mon_cmd.c` — Shared `memmon` hardware & `68030` monitor command dispatcher (`dis`, `asm`, `rb`/`wb`, `db`, `i2cscan`, `rtc`, `temp`, `bootcfg`, `partest`, `reg`, `bp`, `sym`).
* `../rosco_hw/rosco_i2c.c` / `rosco_rtc_ee.c` / `rosco_time.c` / `rosco_delay.c` — DS1307 RTC drivers providing real `time()` timestamps when saving or creating files on the SD card.
* `Makefile` — Builds `xtui.elf` and `xtui.bin` (`hugerom_rosco_m68k_program.ld`) with `FATFS_INC_TIME_DATE_SUPPORT=1`, `-DP_WSLOTS=2`, shared E-Kermit (`../common/ekermit/`), and shared monitor modules (`../memmon/`).
* `Doxyfile` — Doxygen + Graphviz configuration inheriting `../Doxyfile`.
