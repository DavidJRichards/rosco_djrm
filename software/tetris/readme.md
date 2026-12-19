# Rosco Tetris (`rosco_m68k` + Xosera + Kemojo IKBD)

A 60 FPS guideline-inspired **Tetris** implementation for the **rosco_m68k** (MC68030) with **Xosera** 320×240 4bpp graphics and simultaneous keyboard and mouse support via the **Kemojo IKBD Resident Driver** (`libikbd_mouse`).

---

## Features

* **Modern Guideline Mechanics:**
  * **7-Bag Randomizer:** Ensures balanced piece distribution without long droughts.
  * **Wall Kicks:** Automatic horizontal and upward kick checks when rotating near walls or stacked blocks.
  * **Ghost Landing Preview:** Outlined silhouette showing the exact hard-drop destination row.
  * **Hold Box:** Swap the active tetromino once per lock cycle.
  * **Progressive Gravity & Scoring:** Speed ramps up every 10 lines (`100 / 300 / 500 / 800 × level` for Single/Double/Triple/Tetris, plus soft-drop and hard-drop bonuses).
* **Dual Keyboard & Mouse Controls:** Play seamlessly with either the Kemojo USB keyboard (or serial terminal) and a Kemojo-connected mouse, including clickable on-screen HUD buttons.
* **Flicker-Free 60 Hz Xosera Rendering:** Uses double-buffered 320×240 4bpp graphics (`xclock_gfx`) with background save/restore (`gfx_save_rect` / `gfx_restore_rect`) so the mouse cursor glides over the playfield and HUD cleanly.

---

## Controls

### Keyboard
| Key | Action |
| :--- | :--- |
| `Left` / `Right` (or `A` / `D`) | Move piece left / right |
| `Up` (or `W` / `X`) | Rotate clockwise |
| `Z` | Rotate counter-clockwise |
| `Down` (or `S`) | Soft drop (+1 pt per row) |
| `Space` | Hard drop (+2 pts per row) |
| `C` or `H` | Hold / swap active piece |
| `P` | Pause / resume game |
| `R` | Start a new game |
| `Q` | Quit and restore the Xosera text console |

### Mouse
| Input | Action |
| :--- | :--- |
| **Move horizontally over well** | Guides the falling piece to the column under the cursor |
| **Left-Click inside well** | Hard drop |
| **Right-Click anywhere** | Rotate clockwise |
| **Left-Click HUD buttons** | Activate `HOLD [C]`, `PAUSE [P]`, `NEW [R]`, or `QUIT [Q]` |

---

## Project Layout

```text
tetris/
├── Makefile          # Builds tetris.bin (CPU=68030), links libikbd_mouse.a
├── main.c            # 60 Hz VBlank loop, Xosera 320x240 rendering, keyboard & mouse input
├── tetris_game.c     # 10x20 board state, 7-bag RNG, wall kicks, line clears, gravity
├── tetris_game.h     # Game state structures and engine API
├── xclock_gfx.c      # Symlinked from ../xclock/xclock_gfx.c
├── xclock_gfx.h      # Symlinked from ../xclock/xclock_gfx.h
└── README.md
```
---

## Building & Running

### Prerequisites
* `kemojo_ikbd` TSR resident in upper RAM (`/ROSCODE1.BIN`) for Kemojo keyboard and mouse input (falls back gracefully to keyboard-only if the TSR is not loaded).
* `libikbd_mouse.a` built in `../libikbd_mouse/`.

### Compile
From `software/tetris/`, run:

    make clean && make

This produces `tetris.bin`, which can be copied to your SD card (e.g., `/TETRIS.BIN`) or uploaded over serial via Kermit (`make upload` / `make sd`).

---

## License

MIT License — compatible with `rosco_m68k` software examples.
