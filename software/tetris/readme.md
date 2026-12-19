# Rosco Tetris (`rosco_m68k` + Xosera + Kemojo IKBD)

A 60 FPS guideline-inspired **Tetris** implementation for the **rosco_m68k** (MC68030) featuring **Xosera** 320×240 4bpp graphics, **Copper** scanline gradients and line-clear raster bars, **3-channel stereo PCM audio** with Korobeiniki background music, and simultaneous keyboard and mouse controls via the **Kemojo IKBD Resident Driver** (`libikbd_mouse`).

---

## Features

* **Modern Guideline Mechanics:**
  * **7-Bag Randomizer:** Ensures balanced piece distribution without long droughts.
  * **Wall Kicks:** Automatic horizontal and upward kick checks when rotating near walls or stacked blocks.
  * **Ghost Landing Preview:** Outlined silhouette showing the exact hard-drop destination row.
  * **Hold Box:** Swap the active tetromino once per lock cycle.
  * **Progressive Gravity & Scoring:** Speed ramps up every 10 lines (`100 / 300 / 500 / 800 × level` for Single/Double/Triple/Tetris, plus soft-drop and hard-drop bonuses).
* **Xosera Copper Visual Effects (`tetris_copper.c`):**
  * **Scanline Sky Gradients:** Dynamically reprograms Palette A index 1 (`COL_NAVY`) across 16 vertical bands every frame with zero CPU overhead.
  * **Level Color Themes:** Cycles through 4 distinct backdrop palettes (Midnight Blue, Twilight Violet, Emerald Abyss, Crimson Nebula) as you advance levels.
  * **Line-Clear Raster Bar:** Injects a bright white/gold horizontal raster bar across the exact scanlines of cleared rows.
* **3-Channel Xosera Stereo Audio (`tetris_sound.c`):**
  * **Non-Blocking VBlank Sequencer:** Uses 32-byte square and triangle waveforms stored in upper Tile RAM (`XR_TILE_ADDR + 0x0F00`) so VRAM stays 100% dedicated to graphics.
  * **Parallel Music & SFX:** Plays the Korobeiniki (Tetris Type-A) lead (`AUD1`) and bassline (`AUD2`) in stereo while keeping `AUD0` dedicated to move, rotate, hard-drop, hold, line-clear, and game-over sound effects.
* **Dual Keyboard & Mouse Controls:** Play seamlessly with either the Kemojo USB keyboard (or serial terminal) and a Kemojo-connected mouse, including clickable on-screen HUD buttons.
* **Flicker-Free 60 Hz Dirty-Rectangle Rendering:** Uses double-buffered 320×240 4bpp graphics (`xclock_gfx`) with combined dirty-box blits (`gfx_present_rect`) and background save/restore (`gfx_save_rect` / `gfx_restore_rect`).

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
| `B` | Toggle background music (Korobeiniki) on / off |
| `M` | Mute / unmute all audio (music + SFX) |
| `P` | Pause / resume game |
| `R` | Start a new game |
| `Q` | Quit cleanly (disables Copper & audio, restores text console) |

### Mouse
| Input | Action |
| :--- | :--- |
| **Move horizontally over well** | Guides the falling piece to the column under the cursor |
| **Left-Click inside well** | Hard drop |
| **Right-Click anywhere** | Rotate clockwise |
| **Left-Click HUD buttons** | Activate `HOLD [C]`, `PAUSE [P]`, `NEW [R]`, or `QUIT [Q]` |

---

## Project Layout

    tetris/
    ├── Makefile          # Builds tetris.bin (CPU=68030), links libikbd_mouse.a
    ├── main.c            # 60 Hz VBlank loop, dirty-rect rendering, keyboard & mouse input
    ├── tetris_game.c/.h  # 10x20 board state, 7-bag RNG, wall kicks, line clears, gravity
    ├── tetris_copper.c/.h# Xosera Copper scanline gradients, level themes, line-clear bar
    ├── tetris_sound.c/.h # 3-channel stereo Xosera audio (Korobeiniki BGM + SFX)
    ├── xclock_gfx.c/.h   # Symlinked from ../xclock/
    └── README.md

---

## Building & Running

### Prerequisites
* `kemojo_ikbd` TSR resident in upper RAM (`/ROSCODE1.BIN`) for Kemojo keyboard and mouse input (falls back gracefully to keyboard-only if the TSR is not loaded).
* `libikbd_mouse.a` built in `../libikbd_mouse/`.

### Compile
From `software/tetris/`, run:

    make clean && make

This produces `tetris.bin`, which can be copied to your SD card (e.g., `/TETRIS.BIN`) or uploaded over serial via Kermit.

---

## License

MIT License — compatible with `rosco_m68k` software examples.
