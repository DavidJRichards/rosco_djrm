# rosco_m68k Classic v2 (68030) Multi-Bus Temperature & Event Data Logger

A standalone C data-logging application and modular hardware driver suite for the **rosco_m68k Classic v2 (68030)** single-board computer, interfaced via a custom **ATF22V10C (Revision 26)** expansion bus bridge.

It combines **I2C**, **Dallas 1-Wire**, **hardware interrupts (`IRQ2`)**, **non-volatile EEPROM storage**, and **onboard status LEDs** into an interactive, persistent environment logger with CSV export and macOS Python plotting support.

---

## Hardware Architecture

The expansion board connects to the **rosco_m68k Classic v2 (68030)** expansion header (`JP3`) and uses an **ATF22V10C PLD** for hex-field address decoding above the onboard MC68681/XR68C681 DUART (`0x00F00001`–`0x00F0003F`) with an open-drain `/DTACK` handshake.

### Memory-Mapped Registers

| Address | Register | Access | Function |
| :--- | :--- | :--- | :--- |
| `0x00F00043` | `SERIAL_PORT` | R/W | **Bit 0:** I2C `SDA` (Pin 21)<br>**Bit 1:** I2C `SCL` (Pin 22) + Activity LED (Pin 17)<br>**Bit 2:** 1-Wire `OW_DQ` (Pin 23) + Activity LED (Pin 16) |
| `0x00F0004D` | `IO_PORT` | R | **Bit 1:** Active-low push-button input (PLD Pin 11, 4.7 kΩ pull-up) |
| `0x00F0004F` | `OW_READ` | R | **Bit 1:** Direct 1-Wire `OW_DQ` bus state readback |
| `0x00F0001D` | `DUART_OPR_SET` | W | Onboard DUART Output Port Set (`0x08` = Red LED ON) |
| `0x00F0001F` | `DUART_OPR_CLR` | W | Onboard DUART Output Port Clear (`0x08` = Red LED OFF) |

### Peripherals & Interrupts

* **DS1307 Real-Time Clock (`I2C 0x68`):** Provides battery-backed timestamps (`YYYY-MM-DD HH:MM:SS`) and outputs a **1 Hz square wave (`SQW`)** routed via an isolation jumper to **JP3 Pin 28 (`IRQ2`, Autovector 26)**.
* **AT24C32 4 KB EEPROM (`I2C 0x50`):** Provides 4,096 bytes (`0x0000`–`0x0FFF`) of non-volatile circular ring-buffer storage.
* **DS18B20 Digital Thermometer (`1-Wire`):** 12-bit temperature sensor (`0.0625 °C` resolution) with 64-bit ROM serial number and CRC-8 verification.
* **Manual Sample Push-Button (`PLD Pin 11`):** Coupled to **JP3 Pin 28 (`IRQ2`)** through a **Schottky diode** (`BAT85` / `1N5819`, cathode toward Pin 11) so button presses trigger immediate `IRQ2` interrupts without back-feeding `SQW`.

---

## Standalone Driver Modules

All hardware drivers are self-contained and depend only on `<stdint.h>` and `<stdbool.h>`:

* **`rosco_i2c.h` / `rosco_i2c.c`:** Bit-banged ~90 kHz I2C master (`START`, `STOP`, `ACK`/`NACK`, 8-bit register helpers).
* **`rosco_rtc_ee.h` / `rosco_rtc_ee.c`:** DS1307 BCD clock/calendar + 1 Hz `SQW` control, and 24C32 16-bit addressed EEPROM read/write with acknowledge polling.
* **`rosco_ds18b20.h` / `rosco_ds18b20.c`:** Microsecond-calibrated 1-Wire reset/presence, ROM read with CRC-8 check, and 12-bit temperature conversion.
* **`rosco_io_irq.h` / `rosco_io_irq.c`:** `IRQ2` (Vector 26) assembly ISR (`ori.w #0x0200, (%sp)` masks only `IRQ1`/`IRQ2` so the onboard 100 Hz DUART timer and 1 Hz green heartbeat LED continue running at full speed).

---

## 24C32 4 KB EEPROM Layout

| Offset | Size | Description |
| :--- | :--- | :--- |
| `0x0000`–`0x0001` | 2 bytes | Magic header (`'R'`, `'L'` = `0x52, 0x4C`) |
| `0x0002`–`0x0003` | 2 bytes | Total recorded sample count (`uint16_t`, big-endian) |
| `0x0004`–`0x0005` | 2 bytes | Saved logging interval in seconds (`uint16_t`, big-endian) |
| `0x0006`–`0x0007` | 2 bytes | Reserved |
| `0x0008`–`0x0FFF` | 4,088 bytes | **511 circular log slots × 8 bytes each** (`YY, MM, DD, HH, MM, SS, Temp_Hi, Temp_Lo` in `0.1 °C`) |

---

## Building & Running

Build with the `rosco_m68k` GCC toolchain and upload over serial via C-Kermit:

```bash
make
make upload term
```

### Interactive Serial Controls

| Key / Input | Action |
| :--- | :--- |
| **Board Button** | Immediately samples temperature and writes a `[BUTTON]` record to EEPROM |
| **`+`** / **`-`** | Increase or decrease the logging interval by **5 seconds** (saved to EEPROM) |
| **`p`** | Cycle logging presets: `2s` → `5s` → `10s` → `30s` → `60s` → `300s` (saved to EEPROM) |
| **`d`** | Dump all stored EEPROM log slots in human-readable format |
| **`e`** | Export stored EEPROM records as RFC-4180 CSV (`slot,timestamp,temp_c`) |
| **`c`** | Clear the EEPROM record counter back to `0` |
| **`q`** | Disarm `IRQ2`, park DS1307 `SQW` high (`Hi-Z`), and return to bootloader |

---

## Exporting & Plotting Data on macOS

1. Press **`e`** in the serial terminal to print the CSV block:
   ```text
   --- BEGIN CSV ---
   slot,timestamp,temp_c
   1,2026-11-19 20:05:02,22.0
   2,2026-11-19 20:05:38,22.0
   ...
   --- END CSV ---
   ```
2. Save the lines between `--- BEGIN CSV ---` and `--- END CSV ---` as **`log.csv`**.
3. Plot the chronologically sorted temperature curve using Python 3 and `matplotlib`:

   ```bash
   pip3 install matplotlib
   python3 -c "import csv, datetime as dt, matplotlib.pyplot as plt; rows = sorted((dt.datetime.fromisoformat(r['timestamp']), float(r['temp_c'])) for r in csv.DictReader(open('log.csv'))); plt.plot(*zip(*rows), marker='o'); plt.title('rosco_m68k DS18B20 Log'); plt.ylabel('Temp (°C)'); plt.xticks(rotation=30); plt.grid(True); plt.tight_layout(); plt.show()"
   ```

### Sample Output Chart

Save your exported plot as `sample_log_chart.png` in the project directory to display it in the README:

![rosco_m68k DS18B20 Temperature Log](sample_log_chart.png)
