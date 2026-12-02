# xview — Xosera 256-Color Raw Image Viewer for `rosco_m68k`

`xview` is a lightweight bitmap viewer for the **rosco_m68k** retro computer equipped with a **Xosera** FPGA video adapter. It scans the SD card for `.RAW` images, presents a numbered file chooser, and displays 256-color (8-bpp) indexed images in both **4:3 (`320×240`)** and **16:9 widescreen (`424×240`)** modes before cleanly restoring the text console.

---

## Features

* **Numbered File Chooser:** Automatically scans the SD card root directory for `.RAW` files and lets you select images by number (pressing **Enter** loads `#1`; `0` or `Q` exits to the shell).
* **Dual Aspect Ratios:** Detects `320×240` (4:3, `640×480` output with 2×2 pixel doubling) and `424×240` (16:9 widescreen, `848×480` output with 2×2 pixel doubling) from the file header.
* **Self-Contained `.RAW` Format (`XRAW`):** Bundles a 16-byte header, a 256-entry 12-bit (`0x0RGB`) palette, and raw 8-bpp pixel data into a single FAT 8.3-compatible `.RAW` file.
* **Low Memory Footprint:** Streams pixel data directly from the SD card into Xosera VRAM via an 8 KB chunk buffer rather than buffering the entire frame in main RAM.
* **Clean Console Restoration:** Restores Playfield A to 1-bpp `8×16` text mode (`80×30` or `106×30`), resets the standard 16-color ANSI palette, and performs a clean `_WARM_BOOT()` so resident drivers (such as `kemojo_ikbd`) and `/SHELL.BIN` continue working normally.

---

## `.RAW` File Format (`XRAW`)

All multi-byte fields are stored in **big-endian** byte order for native Motorola 68000 access:

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0x00` | 4 bytes | `magic` | ASCII `"XRAW"` signature |
| `0x04` | 2 bytes | `width` | Image width in pixels (`320` or `424`) |
| `0x06` | 2 bytes | `height` | Image height in pixels (`240`) |
| `0x08` | 8 bytes | `reserved` | Zero-padded reserved bytes |
| `0x10` | 512 bytes | `palette` | 256 × 16-bit Xosera color words (`0x0RGB`) |
| `0x210` | `width × height` | `pixels` | Raw 8-bpp palette-indexed pixels (`76,800` or `101,760` bytes) |

---

## Converting Images on a PC (`png2xosera.py`)

Use `png2xosera.py` (requires Python 3 and `Pillow`) to convert any PNG, JPEG, or BMP into a `.RAW` file quantized to an adaptive 256-color palette with Floyd–Steinberg dithering:

```bash
pip install pillow

# Convert to 320x240 (4:3)
python png2xosera.py photo.png TEST.RAW

# Convert to 424x240 (16:9 widescreen)
python png2xosera.py wallpaper.png WIDE.RAW --wide
```

*(Note: Keep filenames in uppercase FAT **8.3** format, such as `TEST.RAW` or `WIDE.RAW`, when copying to the SD card.)*

---

## Building `xview.bin`

`xview` builds against the `rosco_m68k` SDK (`libsdfat`) and `xosera_m68k_api`:

```makefile
PROGRAM=xview
SOURCES=xview.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

include ../xosera_m68k_api/common_xosera_m68k.mk
```

Compile with:

```bash
make clean && make
```

Copy `xview.bin` and your `.RAW` image files to the root directory of your FAT32 SD card.

---

## Usage on `rosco_m68k`

1. Launch `xview.bin` from your menu or shell.
2. `xview` lists all `.RAW` files found in the SD card root:
   ```text
   === Xosera Raw Image Viewer ===

     [ 1] TEST.RAW
     [ 2] WIDE.RAW

   Select image [1-2] (Enter=1, 0/Q=Exit):
   ```
3. Enter a number and press **Enter** (or press **Enter** alone for `[1]`).
4. Press any key while viewing an image to return to the file list, or enter `0` / `Q` at the menu to exit back to the shell.

---

## How It Works Internally

1. **SD Mount & Directory Scan:** Initializes `libsdfat` (`SD_check_support()` / `SD_FAT_initialize()`) and iterates through `"/"` using `fl_opendir()` / `fl_readdir()` to collect up to 32 `.RAW` filenames.
2. **Header & Resolution Setup:** Reads the 16-byte `XRAW` header and 512-byte palette. Compares `hdr.width` against `xosera_vid_width()` (`640` vs. `848`) and calls `xosera_init()` only when a hardware resolution switch is required.
3. **VRAM & Palette Upload:** Blanks both playfields during transfer, writes the 256 palette entries into XR Color Memory A (`XR_COLOR_A_ADDR`), enables all 4 VRAM nibble write masks (`SYS_CTRL` low nibble `0x0F`), and streams pixel words sequentially to VRAM starting at `0x0000`.
4. **Display Enable:** Configures `PA_GFX_CTRL` to `0x0065` (8-bpp bitmap mode with 2× horizontal and 2× vertical pixel repeat) and sets `PA_LINE_LEN` to `width / 2` words per scanline.
5. **Exit Cleanup:** On keypress, disables copper/interrupts, restores `PA_GFX_CTRL` (`0x0000`) and `PA_TILE_CTRL` (`0x000F`) for `8×16` text mode, resets the 16-color ANSI palette, and performs a clean `_WARM_BOOT()` on exit.
