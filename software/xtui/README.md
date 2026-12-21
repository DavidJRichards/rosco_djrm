# xtui — Zero-Allocation Text UI Framework & File Commander for rosco_m68k

`xtui` is a bare-metal, zero-`malloc` **Text User Interface (TUI) library** and **Dual-Pane SD File Commander** built for **rosco_m68k Classic v2 (68030)** and **Xosera** text modes (`640x480` `80x30` default, scaling dynamically up to `848x480` `106x60`).

---

## 1. Visual Layout & ANSI / CP437 UI Mockup

```text
┌──────────────────────────────────────────────────────────────────────────────┐
│ ROSCO COMMANDER  [TAB]Pane [X]Run [H]Hex [I]Info [1/2]Drv [Q]Quit            │
╔══════════════════════════════════════╗┌──────────────────────────────────────┐
║ /SOFTWARE/XCLOCK                     ║│ /SOFTWARE/XCLOCK/README.MD           │
╟──────────────────────────────────────╢├──────────────────────────────────────┤
║ [..]                                 ║│ # xclock — Xosera Graphical RTC Cloc█│
║ [DOCS]                               ║│                                     ░│
║ Makefile                        412  ║│ `xclock` is a bare-metal `320x240`  ░│
║ README.md                      4890  ║│ 16-color (`4-bpp`) Xosera graphical ░│
║ main.c                        11240  ║│ clock, live DS18B20 temperature     ░│
║ xclock.bin                    29696 █║│ monitor, and 24C32 I2C EEPROM data- ░│
║ xclock.elf                    84120 ░║│ log viewer for the **rosco_m68k     ░│
║ xclock_gfx.c                   6420 ░║│ Classic v2 (68030)** expansion      ░│
║ xclock_gfx.h                   2180 ░║│ board.                              ░│
║ xclock_log.c                   8910 ░║│                                     ░│
║ xclock_log.h                   1540 ░║│ ----------------------------------- ░│
║                                     ░║│                                     ░│
║         [ ▒▒ Inverted Mouse ]       ░║│ ## 1. Hardware & Firmware           ░│
║         [    Pointer Block  ]       ░║│                                     ░│
╚══════════════════════════════════════╝└──────────────────────────────────────┘
│ Dir:/SOFTWARE/XCLOCK (11) | View:/SOFTWARE/XCLOCK/README.MD [TXT] | Enter:Open│
└──────────────────────────────────────────────────────────────────────────────┘
```

### Visual Elements Shown Above
* **Active Focus Highlighting:** The focused pane (`Left` above) switches automatically from a single-line cyan border (`┌─┐`) to a bold double-line yellow border (`╔═╗`), while the selected row highlights in reverse video (`xclock.bin`).
* **Proportional Scrollbars (`█` / `░`):** Right-edge scrollbar thumbs scale dynamically against total item count and visible rows.
* **Hardware-Free Mouse Cursor:** Reads `(X, Y, Buttons)` directly from `kemojo_ikbd` (`0x000003F8`) and inverts the foreground/background attribute (`attr ^ 0x77`) of the hovered cell without corrupting underlying text.

---

## 2. Design Philosophy

`xtui` is engineered specifically for eventual integration into **boot menus, `memmon`, or ROM Stage 2** on the 68030:

1. **Zero Heap Allocation (100% Static `.bss`):** All shadow buffers (`cur_buf` / `prev_buf` for up to `106x60` cells = `12.7 KB`) and preview buffers live in static `.bss` with zero `malloc()` / `free()` fragmentation.
2. **Shadow-Buffer Dirty-Span Rendering:** `xtui_refresh()` diffs `cur_buf` against `prev_buf` and emits ANSI cursor-positioning (`ESC[y;xH`) and SGR color (`ESC[3x;4xm`) sequences *only* for changed character runs—keeping Xosera `XANSI` and serial terminal updates fast and flicker-free.
3. **Callback-Driven Virtual Lists (`xtui_row_cb_t`):** Lists do not own or duplicate string arrays; instead, a lightweight row callback formats visible rows on demand, making it trivial to browse large SD directories, hex dumps, or live serial scrollback buffers.
4. **Resolution-Adaptive Geometry:** Queries active Xosera playfield dimensions (`640x480` -> `80x30` default, or `106x30` / `80x60` / `106x60` via `vidmode`) at `xtui_init()` and proportions panes automatically.
5. **Unified Keyboard & Mouse Input:** Normalizes raw serial/IKBD characters, VT100/ANSI arrow/paging escape sequences, and `kemojo_ikbd` mouse clicks into a single `xtui_event_t` stream.

---

## 3. Commander Demo Controls (`xtui_demo`)

| Input | Action |
| :--- | :--- |
| **`Up` / `Down`** or **Mouse Click** | Move selection bar in active pane (clicking an inactive pane focuses it; clicking the selected row opens/executes it) |
| **`PgUp` / `PgDn` / `Home` / `End`** | Jump a full page or to the top/bottom of the list |
| **`Tab`** | Switch active focus between the **Left (Directory)** and **Right (Viewer)** panes |
| **`Enter`** | Enter directory (`[DIR]` / `[..]`), execute `.BIN` program, or load file into the right-hand viewer |
| **`X`** | Explicitly execute the selected binary file at `_LOAD_ADDRESS` (`0x00080000` with `68030` `CACR` cache flush) |
| **`H`** | Toggle the right-hand viewer between **ASCII Text (`[TXT]`)** and **8-Byte Hex Dump (`[HEX]`)** |
| **`I`** | Open a modal **File Properties** dialog showing exact byte size and type |
| **`1` / `2`** | Select SD drive `0:` or `1:` and reload root directory |
| **`Q`** or **`Esc`** | Exit `xtui_demo` and restore the standard Xosera text console |

---

## 4. Core Library API (`xtui.h`)

* **Lifecycle & Screen Metrics:** `xtui_init()`, `xtui_shutdown()`, `xtui_cols()`, `xtui_rows()`
* **Cell & Box Primitives:** `xtui_clear()`, `xtui_putc()`, `xtui_puts()`, `xtui_puts_clipped()`, `xtui_fill_rect()`, `xtui_draw_box()`, `xtui_draw_hline()`
* **Widgets & Dialogs:** `xtui_list_draw()`, `xtui_list_handle_event()`, `xtui_message_box()`
* **Flush & Input:** `xtui_refresh()`, `xtui_poll_event(&ev)`

---

## 5. Building, Documentation & Uploading

From `software/xtui/` (or via top-level `software/Makefile`):

    # Build xtui_demo.elf and xtui_demo.bin
    make

    # Generate Doxygen + Graphviz SVG call graphs
    doxygen && open docs/doxygen/html/index.html

    # Build and upload to SD card via serial E-Kermit
    make sd

To run from `memmon` (`030>` prompt):

    030> load /xtui_demo.bin
    030> go
