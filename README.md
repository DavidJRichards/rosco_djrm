# rosco_djrm — rosco_m68k Classic v2 (68030) Expansion Hardware & Software Suite

![boards](./images/rosco_djrm.png)

Hardware expansion board, ATF22V10C GAL address-decoding firmware, and bare-metal 68030 / Xosera software utilities for the **rosco_m68k Classic v2**.

---

## 1. Expansion Board Hardware Architecture

The expansion board connects to motherboard **JP3** (`IOSEL`, `A1`–`A6`, `/AS`, `/LDS`, `R/W`, `D0`–`D7`, `/DSACK0`) and decodes two I/O pages above the onboard XR68C681 DUART (`$00F00000`–`$00F0003F`) using two daisy-chained **ATF22V10C** PLDs:

```text
                      rosco_m68k JP3 Expansion Bus
  (IOSEL, A6..A1, /AS, /LDS, R/W, D0..D7, /DSACK0, +5V, GND)
                                   │
                    ┌──────────────┴──────────────┐
                    ▼                             │
       ┌─────────────────────────┐                │
       │   PLD #1: rosco_22v10_io│                │
       │      (ATF22V10C)        │                │
       ├─────────────────────────┤                │
       │ • Decodes \$F00043..\$4F│                │
       │ • Pre-decodes \$F0005x  │                │
       │ • Open-drain /DSACK0    │                │
       │   (via 1N4148 to JP3-57)│                │
       └──┬──────────┬────────┬──┘                │
          │          │        │                   │
   I2C (SDA/SCL)   1-Wire   /CARD_CS              │
   +4.7k pullups   (Pin 23) (Pin 20)              │
          │          │        │                   │
          ▼          ▼        ▼                   │
   ┌────────────┐ ┌───────┐ ┌──────────────────┐  │
   │  Tiny RTC  │ │DS18B20│ │PLD #2:           │  │
   │ DS1307 RTC │ │ Temp  │ │rosco_22v10_par   │  │
   │ 24C32 4KB  │ │Sensor │ │   (ATF22V10C)    │  │
   │  EEPROM    │ └───────┘ └────┬────────┬────┘  │
   └─────┬──────┘                │        │       │
         │ 1 Hz SQW              ▼        ▼       │
         └─► IRQ2         ┌──────────┐ ┌──────────┐
                          │  Port A  │ │  Port B  │
                          │74HCT541/ │ │74HCT541/ │
                          │74HCT574  │ │74HCT574  │
                          │8-In/8-Out│ │8-In/8-Out│
                          └──────────┘ └──────────┘
```

### Schematics & Prototype Photos

| Schematic | Prototype |
| :---: | :---: |
| ![schematic](images/hardware_schematic_v2.svg) | ![prototype](images/prototype.png) |

* Detailed hardware notes: **[hardware.md](hardware.md)**

---

## 2. Memory-Mapped I/O Register Map (`$00F00043`–`$00F00057`)

All registers sit on **odd (lower byte) addresses** (`/LDS = 0`) and assert open-drain `/DSACK0` via PLD #1 Pin 19 (`1N4148` diode to JP3 Pin 57):

| Address | PLD | R/W | Function | Bit Assignments |
| :--- | :---: | :---: | :--- | :--- |
| **`$00F00043`** | PLD #1 | **W** | I2C & 1-Wire Open-Drain Latches | `D0`: `SDA_LATCH` (`0`=pull low, `1`=release)<br>`D1`: `SCL_LATCH` (`0`=pull low, `1`=release)<br>`D2`: `OW_LATCH` (`0`=pull low, `1`=release) |
| **`$00F00043`** | PLD #1 | **R** | I2C Bus Line Sense | `D0`: Live `SDA` pin state<br>`D1`: Live `SCL` pin state |
| **`$00F0004D`** | PLD #1 | **R** | Pushbutton / Direct Input Sense | `D1`: `SIGNAL_IN2` (Board button on PLD #1 Pin 11) |
| **`$00F0004F`** | PLD #1 | **R** | Loopback & 1-Wire Bus Read | `D0`: `SDA_LATCH` readback<br>`D1`: Live `OW_DQ` pin state (DS18B20 data) |
| **`$00F00051`** | PLD #2 | **R** | Parallel Port A Input (`74HCT541 #1`) | `D7..D0`: 8-bit buffered digital inputs / DIP switches |
| **`$00F00053`** | PLD #2 | **W** | Parallel Port A Output (`74HCT574 #1`) | `D7..D0`: 8-bit edge-latched digital outputs / LEDs |
| **`$00F00055`** | PLD #2 | **R** | Parallel Port B Input (`74HCT541 #2`) | `D7..D0`: 8-bit buffered digital inputs |
| **`$00F00057`** | PLD #2 | **W** | Parallel Port B Output (`74HCT574 #2`) | `D7..D0`: 8-bit edge-latched digital outputs |

## 2a. Flash ROM Slot Map (`$00E00000 – $00EFFFFF`)

The `rosco_m68k` Classic v2 (`hugerom`) Flash ROM is partitioned into dedicated, non-overlapping slots programmed via **`flash_memmon`** (`FLASHMEM.BIN`) and selected at cold boot via **`kemojo_ikbd`** (`ROSCODE1.BIN`) or `bootcfg`:

| Address Range | Size | SST Sectors | Image / Slot | Signature |
| :--- | :--- | :--- | :--- | :--- |
| **`$00E00000 – $00E0FFFF`** | `64 KB` | `0..7` | `rosco_m68k` Boot Firmware (`hugerom`) | Vector table |
| **`$00E10000 – $00E4FFFF`** | `256 KB` | `8..39` | `EmuTOS` ROM (`[E]`) | ROM header |
| **`$00E50000 – $00E6FFFF`** | `128 KB` | `40..55` | `MEMMON_R.BIN` (`[R]` Memmon ROM) | `"MEM0"` (`$4D454D30`) |
| **`$00E70000 – $00EAFFFF`** | `256 KB` | `56..87` | `XTUI_R.BIN` (`[X]` XTUI ROM) | `"XTUI"` (`$58545549`) |

---

## 3. GAL / PLD Equations & Pinouts

### PLD #1 — `rosco_22v10_io` (Bus Decode, Open-Drain I2C / 1-Wire & `/DSACK0`)
* **Source:** [`pld/io`](pld/io) (`ATF22V10C`, Revision 27)
* **Address Field:** `io_addr = [A6, A5, A4, A3, A2, A1, !LDS]` gated by `BUS_VALID = !IOSEL & !AS`.
* **Key Equations:**
  * `CARD_CS = !(MATCH_I2C # MATCH_LEDS # MATCH_SINGLE # MATCH_PAR)` — Active-low master select covering `$F00043`, `$F0004D`, `$F0004F`, and `$F00051`–`$F00057`.
  * `DSACK0.oe = !CARD_CS; DSACK0 = 'b'0;` — Single-product-term open-drain `/DSACK0` acknowledgment covering both PLD #1 and PLD #2.
  * `SDA_LATCH`, `SCL_LATCH`, `OW_LATCH` — Transparent D-latches clocked on `WRITE_I2C = MATCH_I2C & !RW`, driving native open-drain outputs `SDA` (Pin 21), `SCL` (Pin 22), and `OW_DQ` (Pin 23).
  * `D0.oe = !CARD_CS & !A4 & RW; D1.oe = !CARD_CS & !A4 & RW;` — Tri-state data bus drivers active strictly during `$4x` read cycles (preventing bus contention during `$5x` parallel port reads).

### PLD #2 — `rosco_22v10_par` (Dual 8-Bit Parallel I/O Decode)
* **Source:** [`pld/par`](pld/par) (`ATF22V10C`, Revision 01)
* **Inputs:** Daisy-chained `/CARD_CS` (Pin 1) from PLD #1 Pin 20, `A4`–`A1` (Pins 2–5), and `R/W` (Pin 6).
* **Key Equations:**
  * `PAR_ACTIVE = !CARD_CS & A4 & !A3;`
  * `nIN_A_OE = !(SEL_51 & RW);` — Active-low `/OE` for `74HCT541 #1` at `$00F00051`.
  * `OUT_A_CP = !(SEL_53 & !RW);` — Rising-edge clock (`0 -> 1` at end of write cycle) for `74HCT574 #1` at `$00F00053`.
  * `nIN_B_OE = !(SEL_55 & RW);` — Active-low `/OE` for `74HCT541 #2` at `$00F00055`.
  * `OUT_B_CP = !(SEL_57 & !RW);` — Rising-edge clock (`0 -> 1` at end of write cycle) for `74HCT574 #2` at `$00F00057`.

---
## 4. Shared Libraries (`software/common` & `software/rosco_hw`)

Common firmware modules shared across the applications:

* **`software/common/mem_map.h`** — Shared C and GNU-assembler staging buffer definitions (`ROSCO_STAGE_ADDR = $00100000`, `ROSCO_STAGE_MAX_BYTES = $00080000`).
* **`software/common/mon/mon_cmd.[ch]`** — Shared `68030` monitor command engine used by both `memmon` (`RAM`/`ROM`) and `xtui`'s embedded `[!]Sh` shell.
* **`software/common/ekermit/`** — Bidirectional E-Kermit serial file transfer engine (`115200 8N1`).
* **`software/rosco_hw/`** — Calibrated delays, bit-banged I2C (`$00F00043`), DS1307 RTC & 24C32 EEPROM drivers, DS18B20 1-Wire temperature sensor, 511-record circular logger, and parallel port / IRQ2 helpers.

## 4a. Shared Hardware Driver Library (`software/rosco_hw`)

All expansion utilities link against the shared driver modules in **[software/rosco_hw](software/rosco_hw)**:

* `rosco_delay.[ch]` — CPU-speed-calibrated microsecond/millisecond delays (`8 / 12 / 16 MHz` 68030 `CACR`-safe).
* `rosco_i2c.[ch]` — Standard-mode bit-banged I2C master (`$00F00043`).
* `rosco_rtc_ee.[ch]` — DS1307 RTC read/write, 1 Hz `SQW` control, and AT24C32 4 KB EEPROM page/byte access.
* `rosco_ds18b20.[ch]` — 1-Wire ROM ID & CRC-verified DS18B20 temperature conversion (`Pin 23`).
* `rosco_log.[ch]` — Packed 8-byte (`"R3"`, **511-record**) EEPROM circular environmental logger.
* `rosco_parallel.[ch]` & `rosco_io_irq.[ch]` — Parallel Port A/B I/O and pushbutton / `IRQ2` helpers.

---

## 5. Software Suite

| Project | Description | Documentation |
| :--- | :--- | :--- |
| **xtui** | Zero-allocation TUI file commander (`80×30` to `106×60`), full-screen editor, bidirectional E-Kermit (`[G]`/`[S]`), embedded `[!]Sh` monitor shell, `.XRA` viewer, and ROM image (`XTUI_R.BIN` at `$00E70000`) | `software/xtui/README.md` |
| **memmon** | `68030` hardware & symbolic monitor (`MEMMON.BIN` and `MEMMON_R.BIN` at `$00E50000`) with inline assembler, disassembler, bus probe, and EEPROM logger | `software/memmon/memmon.md` |
| **flash_memmon** | Dual-slot SST39SF0x0 Flash ROM programmer (`FLASHMEM.BIN`) for `/MEMMON_R.BIN` (`$00E50000`) and `/XTUI_R.BIN` (`$00E70000`) with byte verification | `software/flash_memmon/README.md` |
| **kemojo_ikbd** | Resident TSR (`ROSCODE1.BIN`) with IKBD keyboard/mouse support, `1 Hz` RTC `IRQ2` heartbeat, DS1307 NVRAM `bootcfg`, and cold-boot ROM/SD launcher | `software/kemojo_ikbd/readme.md` |
| **xview** | Xosera `.XRA` raw image viewer with Python conversion utility (`woodcut`) | `software/xview/readme.md` |
| **xclock / x3d / exptest / disasm / mmu_explore / sdtest** | Analog/digital RTC clock with temperature sparkline, 3D polyhedra demo, expansion diagnostics, `68030` disassembler, PMMU explorer, and SD FAT32 test tool | See project folders in `software/` |
| **`memmon`** | 68030 machine monitor with symbolic disassembler, E-Kermit SD loader (`rxs` with Xosera progress dots & IKBD `Esc` abort), Xosera `vidmode` switcher, and 511-slot EEPROM `logger` | [memmon.md](software/memmon/memmon.md) · [debug.md](software/memmon/debug.md) |
| **`xclock`** | `320×240` `4-bpp` Xosera analog & 7-segment digital clock with DS18B20 sparkline and synchronized 511-record temperature trend graph & scrollable log viewer | [README.md](software/xclock/README.md) |
| **`x3d`** | `320×240` `4-bpp` real-time 3D rotating polyhedra demo (Cube, Pyramid, Octahedron, Icosahedron) with wireframe, depth-cued vertices, and flat-shaded solid modes | [README.md](software/x3d/README.md) |
| **`kemojo_ikbd`** | Position-independent resident TSR (`roscode1.bin`) integrating an Atari ST / PS/2 serial keyboard adapter (DUART Channel B @ `115200 8N1`) and 1 Hz RTC `IRQ2` heartbeat | [readme.md](software/kemojo_ikbd/readme.md) |
| **`exptest`** | Expansion board hardware diagnostic & interactive EEPROM temperature/time logger | [readme.md](software/exptest/readme.md) |
| **`disasm`** | Rework of [68kDisassembler](https://github.com) for `rosco_m68k` with symbol & constant tables | [readme.md](software/disasm/readme.md) · [symbols.md](software/disasm/symbols.md) · [constants.md](software/disasm/constants.md) |
| **`mmu_explore`** | Utility to inspect and experiment with `MC68030` PMMU translation tables | [mmu_readme.md](software/mmu_explore/mmu_readme.md) · [mmu_quickref.md](software/mmu_explore/mmu_quickref.md) |
| **`xview`** | Xosera raw image viewer with Python image conversion helper ( [woodcut](software/xview/woodcut.png) ) | [readme.md](software/xview/readme.md) |
| **xtui** | Zero-allocation Text UI framework & dual-pane SD File Commander with 30/60-row custom box glyphs, `[TXT]`/`[HEX]`/`[INF]` viewer, RTC file timestamps, full-screen `.XRA` image viewer, and `.BIN` runner | [README.md](software/xtui/README.md) |
| **sdtest** | Non-destructive SD card SPI & FAT32 diagnostic utility (`SD_check_support`, `SD_FAT_initialize`, `fl_opendir`, sector dump) | — |
| **Graphics & API Docs** | `320×240` `4-bpp` graphics library developer guide and Doxygen + Graphviz call-graph configuration | [gfx_guide.md](software/gfx_guide.md ) · [Doxyfile](software/Doxyfile) |

