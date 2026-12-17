# xclock — Xosera Graphical RTC Clock & Temperature Logger for rosco_m68k

`xclock` is a bare-metal `320×240` 16-color (`4-bpp`) Xosera graphical clock, live DS18B20 temperature monitor, and 24C32 I2C EEPROM data-log viewer for the **rosco_m68k Classic v2 (68030)** expansion board.

---

## 1. Hardware & Firmware Requirements

* **System:** `rosco_m68k` Classic v2 (`68030` @ 8 / 12 / 16 MHz) with Xosera video (`320×240` 4-bpp bitmap mode).
* **Expansion Peripherals (`0x00F00040`–`0x00F0004F`):**
  * **DS1307 I2C RTC:** Provides live date/time and optional 1 Hz square-wave interrupt (`IRQ2`).
  * **DS18B20 1-Wire Temperature Sensor:** Connected to PLD1 1-Wire pin (Pin 23).
  * **24C32 4 KB I2C EEPROM:** Stores up to **511** timestamped 8-byte (`"R3"` packed format, 4 per 32-byte page) environmental log records shared with `memmon`'s `logger` command.
* **Resident TSR (Optional):** If `kemojo_ikbd` (`roscode1.bin`) is installed, `xclock` detects the 1 Hz hardware `IRQ2` counter at `0x000003F4` and displays `SYNC: 1HZ IRQ2` (automatically failing over to DS1307 register polling / `SYNC: 100HZ` if the `IRQ2` jumper is removed).

---

## 2. Display Modes

### Mode 0 — Analog Dial + Digital Panel (Default)
* **Left Dial (`320×240` 4-bpp):** 60-tick bezel with bold cardinal markers (`12`, `3`, `6`, `9`), white hour hand, cyan minute hand, and red sweep second hand.
* **Right Readout Panel:**
  * Large `HH:MM:SS` digital clock
  * ISO date (`YYYY-MM-DD`)
  * Live DS18B20 temperature (`TEMP: xx.x C`)
  * Hardware status (`RTC : ONLINE` / `FALLBACK` and `SYNC: 1HZ IRQ2` / `100HZ`)
* **Rendering:** Uses a static background framebuffer cache (`bg_fb`) and dirty-rectangle Xosera VRAM blits for flicker-free 1 Hz updates.

### Mode 1 — Large 7-Segment Digital + Rolling Sparkline (`[D]` or `Space`)
* **Top Display:** Full-width beveled 7-segment `HH:MM` (`40×70 px` green digits with unlit ghost segments) + `SS` (`24×44 px` gold digits) and a 1 Hz pulsing colon.
* **Middle Bar:** Date, live DS18B20 temperature, RTC status, and IRQ2 sync indicator.
* **Bottom Sparkline (`272×34 px`):** Auto-scaled rolling trend graph of the most recent **96** temperature samples with whole-degree upper/lower bounds (`5.0°C` minimum span) on the left.

### Mode 2 — Full-Screen Trend Graph & Scrollable Log List (`[G]`)
* **Header:** Displays total buffered sample count, active logging period (`PER:300S`), and 24C32 EEPROM write status (`EE:OFF` / `EE:ON (count/511)`).
* **Left Trend Graph (`180×160 px`):** Auto-scaled 60-sample temperature curve (`5.0°C` minimum span) with horizontal grid lines at exact integer Celsius values, Max / Mid / Min Y-axis labels, and start/end `HH:MM` timestamps along the X-axis.
* **Synchronized Color Coding (Graph & List):**
  * **Green:** Marks the newest/live sample (highlighted in green in the list when `ROWS 1-12` is visible, with a matching green dot and `HH:MM` timestamp on the graph).
  * **White:** Highlights the exact **12 samples** currently displayed in the right-hand table (`ROWS X-Y/ZZZ`), gliding along the curve as you scroll.
  * **Yellow:** Shows surrounding historical context outside the active 12-row list window.
* **Right Record List (`ROWS 1-12/XXX`):** Shows 12 newest-first timestamped entries (`HH:MM:SS  xx.xC`) at a time out of the full **511-record** history buffer.

---

## 3. Keyboard Controls

| Key | Available In | Action |
| :--- | :--- | :--- |
| **`D`** or **`Space`** | All views | Toggle between **Mode 0 (Analog + Digital)** and **Mode 1 (Large 7-Segment + Sparkline)** |
| **`G`** | All views | Toggle **Mode 2 (Full-Screen Graph & Scrollable Log List)** |
| **`T`** | All views | Trigger an immediate DS18B20 temperature reading and append it to the log |
| **`L`** | All views | Toggle **24C32 EEPROM persistence (`EE:ON` / `EE:OFF`)** for newly recorded samples |
| **`+`** or **`-`** | All views | Increase or decrease the logging interval by **5 seconds** (`2s`–`3600s`, saved to EEPROM) |
| **`P`** | All views | Cycle preset logging intervals (**`2s` -> `5s` -> `10s` -> `30s` -> `60s` -> `300s`**, saved to EEPROM) |
| **`N`** / **`U`** | Mode 2 (Graph) | Scroll backward (**`N`**, older) or forward (**`U`**, newer) **1 row** at a time |
| **`M`** / **`I`** | Mode 2 (Graph) | Page down (**`M`**, older) or page up (**`I`**, newer) **12 rows** at a time |
| **`C`** | Mode 2 (Graph) | Clear the 24C32 EEPROM record counter (`0/511`) |
| **`Q`** or **`Esc`** | All views | Exit `xclock` and restore the Xosera text console |

---

## 4. Data Logging & 24C32 EEPROM Storage

* **Startup Seeding:** On launch, `xclock` loads all existing records from the 24C32 EEPROM (`"R3"` 8-byte packed format, up to **511** slots) into RAM so historical data from `memmon`'s `logger` or earlier `xclock` runs appears immediately.
* **Sampling Cadence:** Temperature is sampled automatically at the configured EEPROM period (default **`10 s`**, shared with `logger` at EEPROM address `0x0004`) right after presenting the current second's frame so the 800 ms 1-Wire conversion never causes the clock hands to stutter.
* **EEPROM Wear Protection:** EEPROM writes default to **`EE:OFF`** at startup (updating RAM graphs/lists live without wearing EEPROM cells). Press **`[L]`** to enable **`EE:ON`** whenever you want samples saved across power cycles.

---

## 5. Building & Uploading (`make sd`)

From `software/xclock/`:

```bash
# Build xclock.elf and xclock.bin
make

# Build, send 'rxs' to memmon over serial, and upload xclock.bin to SD card via C-Kermit
make sd
```

To run from `memmon` (`030>` prompt):
```text
030> load /xclock.bin
030> go
```
