# figforth — 68000 fig-FORTH 1.0 for rosco_m68k (Xosera + IKBD + FAT32)

A port of **68000 fig-FORTH 1.0** (Kenneth Mantei / HCCH 1982, adapted from Jeff Tranter's `f68k.asm` distribution) for the **rosco_m68k Classic v2 / Pro** (`68030` + Xosera `XANSI` + Kemojo IKBD + `libsdfat`).

It runs inside fig-FORTH's native 16-bit signed address space (`$2100–$7FFE`) while bridging to 32-bit C firmware routines (`$8000+`) for FAT32 screen file persistence (`/FORTH.SCR`), plain-text `INCLUDE` file streaming, and a full-screen `16 × 64` Xosera screen editor (`EDIT`).

---

## Part 1: Architecture & Porting Changes

### 1. Memory Map & 16-Bit vs. 32-Bit Coexistence
68000 fig-FORTH uses 16-bit sign-extended indirect threaded code (`MOVE.W (A4)+,A5`, `MOVE.W (A5)+,A0`, `JMP (A0)`), requiring its entire dictionary, user page, stacks, and disk buffers to reside below `0x00008000` (`+32 KB`). At the same time, `rosco_m68k` `hugerom` programs load at `0x00002000`, and 32-bit C libraries (`libsdfat`, `printf`) require full 32-bit addressing and a multi-kilobyte stack.

| Address Range | Region | Purpose |
| :--- | :--- | :--- |
| **`0x00000000 – 0x00001FFF`** | System RAM | `68030` Exception Vectors, System Data Block (`SDB`), `VDB` |
| **`0x00002000 – 0x000020FF`** | C Startup (`crt0`) | `hugerom` `_init` / `_postinit` relocation & `_start` |
| **`0x00002100 – 0x000021FF`** | FORTH Vector Table & Drivers | `ENTRY_COLD` (`$2100`), 32-bit C call vectors (`$2104–$2117`), `SAVED_A7` (`$2118`), `XEMIT`/`XKEY`/`XCR`/`XQTERM`/`XRSLW` |
| **`0x00002200 – 0x00002A07`** | Virtual Disk Buffers | `2 × 1,028`-byte screen buffers (`BUF1..BUFE`, `1,024` data bytes + `2` block header + `2` null tail) |
| **`0x00002A08 – 0x00002C07`** | Terminal Input Buffer (`TIB`) | `512`-byte input line buffer & computation stack (`INITS0 = $2C06`) |
| **`0x00002C08 – 0x00002E07`** | User Page & Return Stack | User variables (`USPAG = $2C08`) & FORTH return stack (`INITR0 = $2E06`) |
| **`0x00002F00 – 0x000046B0`** | Core FORTH Dictionary | Precompiled fig-FORTH kernel + `FLUSH`, `EDIT`, `INCLUDE`, `BYE` (`INITDP = $46B0`) |
| **`0x000046B0 – 0x00007FFE`** | User Dictionary Space | `~14.6 KB` free 16-bit dictionary space (`EM = $7FFE`) |
| **`0x00008000+`** | 32-Bit C Bridge & `libsdfat` | `forth_bridge.c` (`forth_rw_block`, `forth_screen_editor`, `forth_include_*`, `kmain`) & FAT32 driver |

* **Exact `ORG $2100` Embedding (`f68k_embed.S`):** `f68k_rosco.asm` is assembled by `vasmm68k_mot -Fbin` at `ORG $2100` so every 16-bit dictionary link (`LFA`), `COLDUS` table entry, and word `CFA` matches its exact runtime DRAM address. `f68k_embed.S` reserves `0x6000` bytes (`0x000020AC–0x000080AB`) in `.text.forth_arena` so all C code links safely at `0x000080AC+`, and `kmain()` copies `f68k_core.bin` into `0x00002100` before jumping to `ENTRY_COLD`.
* **Hardware Stack (`A7`) Isolation Across C Calls:** fig-FORTH's return stack `A7` starts at `INITR0 = $2E06` (with `USPAG` immediately below at `$2C08`). Because `forth_screen_editor()` and `libsdfat` require ~4 KB of stack, `XKEY`, `XRSLW`, `XEDIT`, and `XINCL` save `A7` into `SAVED_A7` (`$2118`), switch `A7` to upper DRAM (`SDB_MEMSIZE - $400`, near `0x004FFC00`), invoke the C function, and restore `A7` on return.

### 2. Console I/O, Cursor & UK Keyboard Adaptation (`TRAP #14`)
* **Firmware Trap Routing (`TRAP #14`):** `EASy68K` `TRAP #15` calls were replaced with `rosco_m68k` `TRAP #14` calls:
  * **`XEMIT` (`D1 = 4`):** Strips bit 7 (`AND.L #$7F,D0`) because fig-FORTH sets bit 7 on the final character of every dictionary word name (`VLIST` / `ID.`), which Xosera `XANSI` would otherwise render as CP437 upper graphics. Translates `BSOUT` (`$08`) into `BS + Space + BS` (`$08, $20, $08`) so Rubout/Backspace visually erases characters on Xosera.
  * **`XKEY` (`D1 = 17`):** Checks `forth_include_getchar()` first when streaming an `INCLUDE` file; otherwise draws a visible green block cursor (`\x1b[0;30;42m \x1b[0;37;40m\b`), waits for `TRAP #14 D1=17` (which drains `ROSCODE1.BIN`'s UK IKBD ring buffer and DUART Channel A), erases the cursor block, and normalizes `$08` to `BSIN` (`$7F`).
  * **`XQTERM` (`D1 = 18`):** Polls `mcCheckInput()` so pressing any key pauses or interrupts `VLIST` and `INDEX`.

### 3. Padded FAT32 Screen File Format (`/FORTH.SCR`)
Standard fig-FORTH expects fixed `1,024`-byte (`16 × 64`) random-access screen blocks, whereas text editors (`xtui` or macOS/VS Code) expect newline-delimited lines. `forth_rw_block()` bridges both worlds using a **1,040-byte fixed stride per screen**:
* Each screen occupies **16 lines × 65 bytes = 1,040 bytes** (`64` printable ASCII characters + `\n` at byte `64`).
* Screen `N` is always located at exact byte offset `N * 1040L`, giving $O(1)$ random `fl_fseek()` reads and in-place writes without shifting subsequent screens.
* Any screen written past EOF automatically extends `/FORTH.SCR` with space-padded `1,040`-byte blank screens.
* Because every line is terminated with `\n` at column 64, `/FORTH.SCR` can be inspected and edited directly inside **`xtui`** (`View` or `Edit`) as well as inside fig-FORTH (`LIST` / `EDIT`).

### 4. Full-Screen `16 × 64` Screen Editor (`EDIT`)
* **FORTH Wrapper (`EDIT`):** Executes `FLUSH` (writing any dirty RAM disk buffers to `/FORTH.SCR`), invokes C `forth_screen_editor(scr#)`, and runs `EMPTY-BUFFERS` (`MTBUF`) on exit so subsequent `LIST` or `LOAD` calls read the updated screen from SD.
* **Xosera `XANSI` Rendering:** Uses `mcPrint()` with 3-parameter SGR escapes (`\x1b[0;30;46m` cyan status bars, `\x1b[1;33;40m` yellow frame, `\x1b[0;30;42m` green block cursor) to render a boxed `16 × 64` grid (`lines 00–15`, `cols 00–63`) with live cursor coordinates, Insert/Overwrite mode, and `MODIFIED` state.

---

## Part 2: User Manual

### 1. Building & Installing
Run `make clean && make` inside `software/figforth`:
```bash
cd software/figforth
make clean && make
```
Copy `figforth.bin` to the root of your SD card as **`FIGFORTH.BIN`** (or run `make stage` in `software/`). Launch `FIGFORTH.BIN` from **`xtui`** (`Enter` or `X`), `shell`, or `memmon` (`run figforth.bin`).

### 2. Interactive Console Basics
* **Uppercase Words:** Standard fig-FORTH 1.0 expects **UPPERCASE** built-in words (`VLIST`, `WORDS`, `LIST`, `LOAD`, `EDIT`, `BYE`).
* **Prompt & Cursor:** When ready for input, fig-FORTH displays `OK` followed by a green block cursor.
* **Editing Input:** Use **Backspace / Rubout** to erase characters to the left and **Enter** to execute the line.
* **Quick Verification:**
```forth
2 3 + .
VLIST
```
*(Press any key during `VLIST` to abort listing.)*

### 3. Working with Screens (`/FORTH.SCR`)
> **Note:** In fig-FORTH, **Screen 0 is reserved** (`BLK = 0` denotes keyboard input rather than a disk block, so `0 LOAD` is invalid). Always store user code in **Screen 1 or higher** (`1 EDIT`, `1 LIST`, `1 LOAD`).

| Command | Stack Effect | Description |
| :--- | :--- | :--- |
| **`n EDIT`** | `( n -- )` | Flush dirty buffers and open Screen `n` (`n >= 1`) in the full-screen `16 × 64` Xosera editor |
| **`n LIST`** | `( n -- )` | Print all 16 lines of Screen `n` to the console and set `SCR` to `n` |
| **`n LOAD`** | `( n -- )` | Compile and execute FORTH source stored in Screen `n` (`n >= 1`) |
| **`-->`** | `( -- )` | Continue loading immediately into the next consecutive screen (`n + 1`) |
| **`FLUSH`** | `( -- )` | Write all modified (`UPDATE`d) disk buffers to `/FORTH.SCR` on the SD card |
| **`n1 n2 INDEX`** | `( n1 n2 -- )` | Display line 0 (comment header) of screens `n1` through `n2` |
| **`INCLUDE FILE.FTH`** | `( -- )` | Stream and compile a plain-text `.FTH` file from the SD card root |
| **`BYE`** | `( -- )` | Close open files, reset screen attributes, and return cleanly to `xtui` / `shell` / `memmon` |

### 4. Full-Screen Editor (`n EDIT`) Controls

| Key | Action |
| :--- | :--- |
| **Arrow Keys** | Move cursor up, down, left, or right across the `16 × 64` screen grid |
| **Home / End** | Jump to column `0` or to the end of text on the current line |
| **Enter** | Move cursor to column `0` of the next line |
| **Backspace / Rubout** | Delete character to the left and shift remaining characters on the line left |
| **Delete (`Del`)** | Delete character under the cursor and shift remaining characters left |
| **Tab / `Ctrl+I`** | Toggle between **INS** (insert) and **OVR** (overwrite) typing modes |
| **`Ctrl+S`** | Save the current screen immediately to `/FORTH.SCR` on the SD card |
| **`Esc`** | Exit editor (prompts `Save changes to SD card before exit? (Y/N)` if modified) |

### 5. Example Session
1. At the `OK` prompt, open Screen 1:
```forth
1 EDIT
```
2. Type a sample definition into Screen 1:
```forth
( Screen 1 - Greeting Demo )
: HELLO  CR ." Hello from rosco_m68k fig-FORTH!" CR ;
: STARS  0 DO 42 EMIT LOOP CR ;
```
3. Press **`Ctrl+S`** to save to `/FORTH.SCR`, then **`Esc`** to exit back to the console.
4. Compile and run your new words:
```forth
1 LOAD
HELLO
20 STARS
```
5. Type **`BYE`** to return to `xtui` (where you can view or edit `/FORTH.SCR` directly).

---

## File Layout

* `f68k_rosco.asm` — 68000 fig-FORTH 1.0 kernel assembled at `ORG \$2100` with `rosco_m68k` `TRAP #14` console/cursor I/O, stack-switching C trampolines, and `FLUSH` / `EDIT` / `INCLUDE` / `BYE` words.
* `forth_bridge.c` — 32-bit C runtime bridge providing padded `1,040`-byte/screen FAT32 block I/O (`/FORTH.SCR`), the Xosera `16 × 64` full-screen editor, plain-text `INCLUDE` file streaming, and `kmain()`.
* `f68k_embed.S` — Reserves `0x000020AC–0x000080AB` for the 16-bit fig-FORTH arena and embeds `f68k_core.bin` in `.rodata`.
* `Makefile` — Builds `f68k_core.bin` (`vasmm68k_mot`) and links `figforth.elf` / `figforth.bin` (`hugerom_rosco_m68k_program.ld`).
