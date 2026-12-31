# xtui — Zero-Allocation TUI File Commander & ROM Service Library (`XTUI.BIN` / `XTUI_R.BIN`)

`xtui` is a zero-heap-allocation dual-pane file commander, previewer, editor host, monitor shell, Serial/TCP Kermit remote host client, and resident Flash ROM service library (`"XAPI"` v1.0 at `0x00E70008`) for the **rosco_m68k Classic v2 / Pro** (`68030` + Xosera `XANSI` + Kemojo IKBD + `libsdfat` + W5500 Ethernet).

It builds both as a standard RAM executable (**`XTUI.BIN`** at `0x00002000`) and as a resident Flash ROM image (**`XTUI_R.BIN`** at `0x00E70000`, `256 KB` slot).

---

## 1. Key Features

* **Adaptive Xosera Display Modes:** Auto-detects `80×30`, `106×30`, `80×60`, and `106×60` (`8×16` and `8×8` fonts) with dynamically uploaded CP437 single/double box-drawing glyphs, scrollbar characters, and tail-preserving box headers (`HOST:...<tail>`).
* **Multi-Partition Dual-Pane Commander (`0:`–`3:`):**
  * **Left & Right SD Panes:** Independent MBR FAT16/FAT32 partition selection (`0:`–`3:` via keys `1`–`4`) with direct cross-partition `[C]opy` and `[M]ove` (`0x00100000` staging buffer).
  * **Right Pane Modes:** Switches dynamically between **Dual-Directory (`DIR`)**, **Text / Markdown Preview (`TXT` / `MD`)**, **FORTH Screen-Numbered Preview (`SCR`)**, **Hex Dump (`HEX`)**, **File Metadata (`INF`)**, and **Kermit Remote Host (`RMT`)**.
* **Shared Editors (`software/common/edit/`):**
  * **General Text Editor (`xedit_core`):** Full-screen ANSI/Xosera editor supporting `LF` (Unix), `CRLF` (DOS), and `CR` (Mac/Atari) line endings with horizontal scrolling (`XEDIT.BIN` standalone or `[E]dit` in `xtui`).
  * **FORTH `16 × 64` Screen Editor (`forth_scr_edit`):** Edits padded `1,040`-byte/screen (`16 × 65`) `.SCR` files shared directly with `figforth` (`n EDIT`), with `PgUp`/`PgDn` screen stepping and `Ctrl+K` line clear.
* **Xosera `.XRA` Raw Image Viewer (`software/common/view/`):** Displays `320×240` and `424×240` 8-bpp (`256`-color) `.XRA` images full-screen and restores the exact previous Xosera text/ANSI console geometry on keypress.
* **Serial & W5500 TCP Kermit Remote Host (`[G]` / `[S]` / `[O]` / `[P]`):**
  * **Dual Transport (`[O]nl`):** Connects to C-Kermit `server` over **DUART Channel A Serial (`115200 8N1`)** or **W5500 SPI Ethernet TCP (`192.168.178.226` -> `host_ip:1649`)**, leaving the serial console completely free during network sessions.
  * **Live Host Commander (`RMT`):** Displays the host's canonical path (`HOST:...<tail>`) and directory listing (`[subdir]`, `..`, filenames, and sizes) for directory navigation (`Enter`), remote text preview (`[V]iew`), bidirectional transfers (`Enter` / `[C]opy`), remote file deletion (`[D]el`), and host printer spooling (`[P]rt` -> `lpr` for both remote files and local SD files).
* **Embedded `68030` Monitor Shell (`[!]Sh`):** Launches the shared `mon_cmd` hardware/symbolic monitor (`part`, `dis`, `asm`, `rb/rw/rl`, `wb/ww/wl`, `db/dw/dl`, `i2cscan`, `rtc`, `temp`, `bootcfg`, `run`, etc.) and returns cleanly to `xtui`.
* **Resident ROM Service API (`0x00E70008`, `"XAPI"` v1.0):** Exports 17 TUI, editor, viewer, Kermit, and monitor functions so small RAM executables (`XKERMIT.BIN`, `KCLI.BIN`, `XEDIT.BIN`, `XVIEW.BIN`, `FIGFORTH.BIN`) can execute shared UI and I/O routines directly out of Flash ROM.

---

## 2. Keyboard & Mouse Controls

| Key / Action | Function |
| :--- | :--- |
| **Up / Down / PgUp / PgDn / Home / End** | Navigate file lists or scroll previews (left/right arrows scroll horizontally in wide `TXT`/`MD` previews) |
| **Tab** or **Mouse Click** | Switch active focus between Left Pane and Right Pane |
| **`1` – `4`** | Select MBR FAT partition **`0:` – `3:`** on the active local SD pane |
| **Enter** | Open directory (`..` or `[subdir]`), run `.BIN` executable, view `.XRA` full-screen, preview text/`.MD`/`.SCR`, or download remote file in `RMT` mode |
| **`X`** | Run selected `.BIN` executable with optional command-line arguments (`rosco_args` at `0x000F0000`) |
| **`C`** | **Copy** selected file between Left and Right panes (across folders, SD partitions `0:`–`3:`, or Remote Host <-> SD card) |
| **`M`** | **Move** selected file between Left and Right SD directories/partitions |
| **`D`** | **Delete** selected file on SD card or on the Remote Host (`RMT` right pane, requires `'Y'` confirmation) |
| **`R`** | **Rename** selected file on SD card |
| **`K`** | **Create Directory** (`MkDir`) in active SD pane |
| **`N`** | **New Empty File** in active SD pane |
| **`E`** | **Edit** selected file in shared text editor (`xedit_core`) or `16 × 64` FORTH screen editor (`forth_scr_edit` for `.SCR`) |
| **`G` / `S`** | **E-Kermit Get** (receive file into active SD folder) / **Send** (transmit selected SD file to host) |
| **`O`** | **Online Kermit Remote Host**: connect right pane to C-Kermit `server` over **Serial** (blank) or **W5500 TCP** (`ip:port`), or disconnect (`FINISH`) |
| **`P`** | **Print** selected remote file (`lpr`)—or upload & spool selected local SD file when connected (`[O]nl`) |
| **`V`** | Toggle right pane between **Dual-Directory (`DIR`)** / **Remote Host (`RMT`)** and **File Preview (`TXT`/`MD`/`SCR`)** |
| **`H` / `I`** | Switch right pane to **Hex Dump (`HEX`)** or **File Info (`INF`)** |
| **`!`** | Open embedded **`xtui>`** `68030` monitor shell (`q` to return) |
| **`Q` / `Esc`** | Exit `xtui` to `roscoOS` shell / warm boot |

---

## 3. Using Kermit Remote Host Mode (`[O]nl`) — Serial or TCP

### Option A: W5500 Ethernet TCP (`192.168.178.226` -> `host_ip:1649`)
1. On your Mac or Linux host, start C-Kermit listening in raw TCP server mode on port `1649`:
   ```bash
   kermit -C "set host *:1649 /raw-socket, enable all, server"
   ```
2. On your `rosco_m68k` Pro inside `xtui`, press **`O`** (`Onl`), type **`192.168.178.x:1649`**, and press **`Enter`**.

### Option B: DUART Channel A Serial (`115200 8N1`)
1. On your Mac or Linux host, start C-Kermit in serial server mode:
   ```bash
   kermit -l /dev/tty.usbserial-2130 -b 115200 -C "set carrier-watch off, enable all, server"
   ```
2. On your `rosco_m68k` Pro inside `xtui`, press **`O`** (`Onl`) and press **`Enter`** on a blank prompt.

### Remote Pane Actions (`RMT`)
* **`Enter`** on `[subdir]` or `..` changes directory on the host and updates `HOST:...<tail>`.
* **`V`** on a remote text/Markdown/FORTH file streams and previews it directly in `xtui` (`V` again returns to `RMT`).
* **`Enter`** or **`C`** on a remote file downloads it into the left-hand SD directory/partition.
* **`Tab`** -> **`C`** on a local SD file uploads it to the host's current folder.
* **`D`** on a remote file deletes it on the host (`REMOTE DELETE`).
* **`P`** on a remote file (or on a local SD file while connected) spools it to the host's default printer (`lpr`).
* **`O`** sends a Kermit `FINISH` packet, closes any active TCP socket, and returns C-Kermit to its `C-Kermit>` prompt.

---

## 4. ROM Build & `"XAPI"` Service Table (`0x00E70008`)

### Building & Flashing `XTUI_R.BIN`
```bash
cd software/xtui
make clean && make && make rom
```
Copy `XTUI_R.BIN` to the root of your SD card, fit the JP3 write-enable jumper, and flash slot **`[2]`** (`/XTUI_R.BIN` -> `0x00E70000`, max `256 KB`) using `FLASHMEM.BIN`.

### ROM Vector Layout (`software/common/xtui_rom_api.h`)
When `XTUI_R.BIN` is flashed at `0x00E70000`, `rom_start.S` places a fixed 32-bit service table at **`0x00E70008`**:

| Offset | Address | Field | Signature |
| :--- | :--- | :--- | :--- |
| `+0x00` | `0x00E70008` | `api_magic` | `0x58415049` (`"XAPI"`) |
| `+0x04` | `0x00E7000C` | `api_version` | `0x00010000` (`v1.0`) |
| `+0x08` | `0x00E70010` | `tui_init` | `void (*)(void)` |
| `+0x0C` | `0x00E70014` | `tui_shutdown` | `void (*)(void)` |
| `+0x10` | `0x00E70018` | `tui_clear` | `void (*)(uint8_t attr)` |
| `+0x14` | `0x00E7001C` | `tui_refresh` | `void (*)(void)` |
| `+0x18` | `0x00E70020` | `tui_cols` | `uint8_t (*)(void)` |
| `+0x1C` | `0x00E70024` | `tui_rows` | `uint8_t (*)(void)` |
| `+0x20` | `0x00E70028` | `tui_draw_box` | `void (*)(int x, int y, int w, int h, bool dbl, const char *title, uint8_t attr)` |
| `+0x24` | `0x00E7002C` | `tui_message_box` | `void (*)(const char *title, const char *line1, const char *line2)` |
| `+0x28` | `0x00E70030` | `tui_confirm_box` | `bool (*)(const char *title, const char *line1, const char *line2)` |
| `+0x2C` | `0x00E70034` | `tui_input_box` | `bool (*)(const char *title, const char *prompt, char *buf, int max_len)` |
| `+0x30` | `0x00E70038` | `edit_text_file` | `bool (*)(const char *path, int cols, int rows)` |
| `+0x34` | `0x00E7003C` | `edit_forth_screen` | `void (*)(const char *scr_path, uint16_t scr_num)` |
| `+0x38` | `0x00E70040` | `rw_forth_block` | `void (*)(const char *scr_path, uint8_t *addr, uint16_t blk, uint16_t is_read)` |
| `+0x3C` | `0x00E70044` | `view_xra_file` | `int (*)(const char *full_path)` |
| `+0x40` | `0x00E70048` | `kermit_get` | `bool (*)(const char *dest_dir)` |
| `+0x44` | `0x00E7004C` | `kermit_send` | `bool (*)(const char *full_path, const char *file_name, uint32_t cluster, uint32_t file_size)` |
| `+0x48` | `0x00E70050` | `mon_shell` | `void (*)(void)` |

Include `"xtui_rom_api.h"` in any RAM program and call `const xtui_rom_api_t *rom = xtui_rom_get_api();` to invoke these routines directly from Flash ROM.
