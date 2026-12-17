# x3d — 3D Rotating Polyhedra Demo for rosco_m68k & Xosera

`x3d` is a real-time, bare-metal `320×240` 16-color (`4-bpp`) 3D graphics demo for the **rosco_m68k Classic v2 (68030)** and **Xosera** video card, using 16-bit integer fixed-point math, perspective projection, back-face culling, and dirty-rectangle VRAM blits.

---

## 1. Features & Rendering Modes

### Polyhedra (`[S]` to Cycle)
1. **Cube** — 8 vertices, 12 edges, 12 triangles (6 distinct face colors)
2. **Square Pyramid** — 5 vertices, 8 edges, 6 triangles
3. **Octahedron** — 6 vertices, 12 edges, 8 triangles
4. **Icosahedron** — 12 vertices, 30 edges, 20 convex equilateral triangles

### Render Modes (`[M]` to Cycle)
* **Wireframe (`WIREFRAME`):** Color-coded 3D edges rendered via integer Bresenham lines (`~24–35 FPS` on a 12 MHz 68030).
* **Ball-and-Stick (`VERTICES`):** Wireframe edges with depth-cued vertex spheres—**bright white** (`COL_WHITE`) for vertices in the front hemisphere (`z > 0`) and **dim gray** (`COL_GRAY`) for vertices in the rear hemisphere (`z <= 0`).
* **Flat-Shaded Solid (`SOLID`):** Scanline-filled triangles with 2D cross-product back-face culling (`~11–18 FPS`).

---

## 2. Keyboard Controls

| Key | Action |
| :--- | :--- |
| **`S`** | Cycle 3D shape (**Cube -> Pyramid -> Octahedron -> Icosahedron**) |
| **`M`** | Cycle render mode (**Wireframe -> Vertices -> Solid**) |
| **`Space`** | Pause or resume 3-axis rotation |
| **`R`** | Reset rotation angles (`ax = 0, ay = 0, az = 0`) |
| **`Q`** or **`Esc`** | Exit `x3d` and restore the Xosera text console |

---

## 3. Architecture Notes

* **Integer Fixed-Point Math:** Uses a 256-entry `8.8` fixed-point sine lookup table (`sin256`) and 32-bit integer perspective projection (`denom = 230 - z`), avoiding all floating-point overhead.
* **Tight Bounding-Box Dirty Rectangles:** Tracks the union of the previous and current projected screen bounding boxes (`prev_x0..x1` ∪ `cur_x0..x1`) so each frame restores and blits only the active ~`120×120` region to Xosera VRAM.
* **Shared Graphics Layer:** Reuses `xclock_gfx.[ch]` (`320×240` `4-bpp` software framebuffer + background restore buffer).

---

## 4. Building & Uploading (`make sd`)

From `software/x3d/`:

```bash
# Build x3d.elf and x3d.bin
make

# Build, send 'rxs' to memmon over serial, and upload x3d.bin to SD card via C-Kermit
make sd
```

To run from `memmon` (`030>` prompt):
```text
030> load /x3d.bin
030> go
```
