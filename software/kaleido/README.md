# Xosera Stained-Glass Kaleidoscope (`rosco_m68k` + Xosera + Kemojo Mouse)

An interactive, real-time 256-color (`320×240` 8bpp) optical kaleidoscope for the **rosco_m68k** (MC68030) with **Xosera** graphics and **Kemojo IKBD** mouse and keyboard controls (`libikbd_mouse`). It supports both **imported `.XRA` images** (such as the Flammarion engraving) and a **real-time physics-driven tumbling stained-glass bead chamber**, complete with a side-by-side **Live Source & Active Wedge Inspector HUD**.

---

## Features

* **Live Source & Active Wedge Inspector HUD (`I` Key Toggle):**
  * Displays a real-time `96×72` thumbnail of the active `.XRA` source texture or tumbling bead chamber on the left (`x = 0..111`) with a live triangular wedge overlay showing the exact mirror slice (`angle` → `angle + wedge_deg`) being sampled.
  * Shows live telemetry (`SRC`, `SYM`, `ANG`, `UV` sampling center, `ZOOM%`, and `RUN` state) alongside the `192×192` circular kaleidoscope viewport (`x = 120..311`).
  * Press `I` anytime to hide the HUD for clean full-screen viewing.
* **Two Visual Sources (`B` Key Toggle):**
  * **Imported `.XRA` Image Mode:** Automatically scans the root of your SD card (`/`) for `.XRA` (`"XRAW"` 256-color) images (prioritizing `/FLAMM.XRA` if present) and supports both `320×240` and center-cropped `424×240` files, with a built-in procedural stained-glass fallback when no SD files are present.
  * **Tumbling Stained-Glass Beads Mode (`kaleido_beads.c`):** Simulates 56 translucent jewel-tone beads, diamond prisms, and triangular glass shards (Ruby, Sapphire, Emerald, Burnished Gold, Amethyst, Turquoise) cascading and overlapping inside a circular chamber with rotating gravity, buoyancy, and mouse-shake impulses.
* **True Optical Mirror Geometries (`M` Key Cycle):**
  * **6-Point Hexagonal (3-Mirror) Mode:** Simulates an equilateral `60°–60°–60°` triangular mirror tube with alternating wedge reflection.
  * **8-Point Octagonal Mode:** `45°` 8-wedge star symmetry.
  * **12-Point Snowflake Mode:** `30°` 12-wedge crystalline symmetry.
* **High-Speed 68030 + Xosera 8bpp Engine:**
  * Uses a 2-pass canonical wedge lookup architecture stored inside cached lower 1 MB RAM (`0x00080000`–`0x000EAFFF`) so only one folded wedge (`~2,450`–`4,850` pixels) is sampled per frame before scattering across the `192×192` circular aperture.
  * Blits to Xosera VRAM using 32-bit `movep.l` bursts (`DATA` + `DATA_2`) synchronized to VBlank.

---

## Controls

### Mouse
| Input | Action |
| :--- | :--- |
| **Move Mouse** | Rotates the mirror angle and glides across the `.XRA` image (or shakes and stirs the bead chamber) |
| **Left-Click** | Cycles to the next `.XRA` image on the SD card (or re-scatters the beads in Bead Mode) |
| **Right-Click** | Pauses / resumes automatic kaleidoscope rotation and bead tumbling |

### Keyboard
| Key | Action |
| :--- | :--- |
| `I` | Toggle the **Live Source & Active Wedge Inspector HUD** on / off |
| `B` | Toggle between **Imported `.XRA` Image Mode** and **Tumbling Stained-Glass Beads Mode** |
| `M` | Cycle symmetry mode (`6-Point Hexagonal` → `8-Point Octagonal` → `12-Point Snowflake`) |
| `N` | Load next `.XRA` image from the SD card |
| `Space` | Pause / resume automatic rotation and bead motion |
| `+` / `-` | Zoom in / out of the kaleidoscope pattern |
| `Q` | Quit cleanly and restore the Xosera text console (including 60-row modes) |
| `Arrows` / `WASD` | Pan the sampling window across the source image (or stir the beads) |
| `[` / `]` | Rotate the mirror angle manually |

---

## Project Layout

    kaleido/
    ├── Makefile           # Builds kaleido.bin (CPU=68030), links libikbd_mouse.a & libsdfat
    ├── main.c             # 8bpp Xosera setup, .XRA loader, 2-pass canonical wedge engine, input loop
    ├── kaleido_beads.c/.h # 56-piece translucent stained-glass bead & shard physics simulator
    ├── kaleido_hud.c/.h   # 8x8 bitmap HUD, source preview thumbnail, and live mirror wedge overlay
    └── README.md

---

## Building & Deploying

### Importing Custom Images
Convert any PNG/JPG to a `320×240` 256-color `.XRA` file using `png2xosera.py` (with optional `--vivid` color enhancement for stained-glass richness) and copy it to the root of your SD card:

    python3 png2xosera.py flammarion.png FLAMM.XRA --vivid

### Compile & Serial Deploy
From `software/kaleido/`, run:

    make clean && make

Or use the shared serial deployment targets (`../common_serial.mk`) with `memmon`:

    make rxg    # Send via Kermit, save to SD card, and launch immediately
    make sd     # Send via Kermit and save to SD card
    make go     # Send via Kermit to RAM and launch

---

## License

MIT License — compatible with `rosco_m68k` software examples.
