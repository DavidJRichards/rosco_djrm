# xlife — Conway's Game of Life & Pattern Editor for rosco_m68k & Xosera

`xlife` is a bare-metal `320×240` 16-color (`4-bpp`) **Conway's Game of Life** simulator, interactive pattern editor, and SD card pattern library (`libsdfat`) for the **rosco_m68k Classic v2 (68030)** and **Xosera** video card.

---

## 1. Features

* **`76×46` Toroidal Arena (`4×4 px` cells):** Wraps seamlessly across top/bottom and left/right borders inside a `320×240` `4-bpp` Xosera bitmap display.
* **Cell Age Color Coding:**
  * **Green (`COL_GREEN`):** Newborn cells (Generation 1)
  * **Cyan (`COL_CYAN`):** Young surviving cells (Generation 2)
  * **Yellow (`COL_YELLOW`):** Long-lived stable/oscillating cells (Generation 3+)
* **Built-In Pattern Library (`[P]` to cycle, `[I]` to stamp at cursor):**
  1. **Glider** — Classic diagonal spaceship
  2. **LWSS** — Lightweight orthogonal spaceship
  3. **R-Pentomino** — Chaotic 1,103-generation methuselah
  4. **Pulsar** — Symmetric period-3 oscillator (`13×13`)
  5. **Gosper Glider Gun** — Infinite glider-emitting factory (`36×9`)
* **Interactive Cursor Editor & SD Card Storage:** Pause at any generation to toggle individual cells, stamp library patterns at any cursor coordinate, single-step generations, and save or load the full `76×46` board as plain ASCII (`/XLIFE.PAT`) on the SD card.
* **Incremental Dirty-Region Blits:** Tracks changed cells and coalesces dirty row bands so Xosera VRAM updates only modified regions.

---

## 2. Keyboard Controls

| Key | Mode | Action |
| :--- | :---: | :--- |
| **`Space`** | All | Toggle between **`RUN`** (continuous simulation) and **`EDIT`** (paused cursor editor) |
| **`W` / `A` / `S` / `D`** | `EDIT` | Move the red editing cursor up, left, down, or right (`W` / `S` also save `/XLIFE.PAT` while in `RUN` mode) |
| **`X`** or **`Enter`** | `EDIT` | Toggle the cell under the cursor alive or dead |
| **`P`** | All | Cycle through the built-in pattern library |
| **`I`** | All | Stamp the selected pattern centered at the current cursor coordinates |
| **`N`** | All | Advance a single generation (`Step`) and enter `EDIT` mode |
| **`R`** | All | Seed the arena with a pseudo-random soup (`~12.5%` density) |
| **`C`** | All | Clear the entire grid (`POP: 0`) and enter `EDIT` mode |
| **`L`** | All | Load `/XLIFE.PAT` from the SD card |
| **`Q`** or **`Esc`** | All | Exit `xlife` and restore the Xosera text console |

---

## 3. SD Card Pattern File Format (`/XLIFE.PAT`)

Patterns are stored on the root of the SD card as plain ASCII text (`76` characters × `46` lines):
* **`O`** — Live cell
* **`.`** — Dead cell

You can edit `/XLIFE.PAT` directly on a PC/Mac or capture evolving boards directly from `xlife`.

---

## 4. Building, Documentation & Uploading (`make sd`)

From `software/xlife/`:

```bash
# Build xlife.elf and xlife.bin
make

# Generate Doxygen + Graphviz SVG call graphs
doxygen && open docs/doxygen/html/index.html

# Build, send 'rxs' to memmon over serial, and upload xlife.bin to SD card via C-Kermit
make sd
```

To run from `memmon` (`030>` prompt):
```text
030> load /xlife.bin
030> go
```
