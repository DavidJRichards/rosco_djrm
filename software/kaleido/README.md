# Xosera Stained-Glass Kaleidoscope (`rosco_m68k` + Xosera + Kemojo Mouse)

An interactive, real-time 256-color (`320×240` 8bpp) optical kaleidoscope for the **rosco_m68k** (MC68030) with **Xosera** graphics and **Kemojo IKBD** mouse and keyboard controls (`libikbd_mouse`). It transforms imported `.XRA` images (such as the Flammarion engraving) or a built-in procedural stained-glass texture into continuously rotating **6-point hexagonal (3-mirror)**, **8-point octagonal**, and **12-point snowflake** mandalas.

---

## Features

* **True Optical Mirror Geometries:**
  * **6-Point Hexagonal (3-Mirror) Mode:** Simulates an equilateral `60°–60°–60°` triangular mirror tube with alternating wedge reflection.
  * **8-Point Octagonal Mode:** `45°` 8-wedge star symmetry.
  * **12-Point Snowflake Mode:** `30°` 12-wedge crystalline symmetry.
* **Automatic `.XRA` Image Discovery:** Scans the root of your SD card (`/`) for `.XRA` (`"XRAW"` 256-color) images (prioritizing `/FLAMM.XRA` if present) and supports both `320×240` and center-cropped `424×240` files, with a built-in procedural stained-glass fallback when no SD files are present.
* **High-Speed 68030 + Xosera 8bpp Engine:**
  * Precomputes quarter-wave sine, `atan2`, mirror-wrap, and 1-quadrant polar lookup tables inside cached lower 1 MB RAM (`0x00080000`–`0x000D5FFF`) for zero per-pixel multiplications or divisions.
  * Blits the circular aperture to Xosera VRAM using 32-bit `movep.l` bursts (`DATA` + `DATA_2`) synchronized to VBlank.
* **Interactive Mouse & Keyboard Controls:** Turn the virtual tube and tumble the chamber with mouse movement, cycle images with a click, or adjust zoom and symmetry from the keyboard.

---

## Controls

### Mouse
| Input | Action |
| :--- | :--- |
| **Move Mouse** | Rotates the mirror angle and glides the sampling window across the source image |
| **Left-Click** | Cycles to the next `.XRA` image on the SD card (or toggles auto-spin if only one image is loaded) |
| **Right-Click** | Pauses / resumes automatic kaleidoscope rotation |

### Keyboard
| Key | Action |
| :--- | :--- |
| `M` | Cycle symmetry mode (`6-Point Hexagonal` → `8-Point Octagonal` → `12-Point Snowflake`) |
| `N` | Load next `.XRA` image from the SD card |
| `Space` | Pause / resume automatic rotation |
| `+` / `-` | Zoom in / out of the stained-glass pattern |
| `Q` | Quit cleanly and restore the Xosera text console (including 60-row modes) |

---

## Project Layout

    kaleido/
    ├── Makefile      # Builds kaleido.bin (CPU=68030), links libikbd_mouse.a & libsdfat
    ├── main.c        # 8bpp Xosera setup, .XRA loader, polar LUT engine, mouse/keyboard loop
    └── README.md

---

## Building & Running

### Importing Custom Images
Convert any PNG/JPG to a `320×240` 256-color `.XRA` file using `png2xosera.py` (with optional `--vivid` color enhancement for stained-glass richness) and copy it to the root of your SD card:

    python3 png2xosera.py flammarion.png FLAMM.XRA --vivid

### Compile
From `software/kaleido/`, run:

    make clean && make

This produces `kaleido.bin`.

---

## License

MIT License — compatible with `rosco_m68k` software examples.
