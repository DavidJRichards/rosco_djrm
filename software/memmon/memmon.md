# rosco_m68k Classic v2 (68030) Monitor, TSR Bootloader & Expansion Suite

An interactive 68000/68030 machine-code monitor (`memmon`), resident Kemojo IKBD + RTC `IRQ2` TSR bootloader (`kemojo_ikbd`), symbol-aware disassembler, single-line assembler, Xosera display mode switcher, E-Kermit receiver, and multi-bus data logger for the **rosco_m68k Classic v2 (68030)** with dual-PLD I/O and parallel expansion hardware.

## Features

* **Resident Bootloader & TSR (`kemojo_ikbd`):**
  * Installs a pure position-independent TSR at the top of RAM (`ram_top - 0x2000`) supporting Kemojo IKBD keyboard/mouse input alongside Channel A serial.
  * Hooks **Level 2 (`IRQ2`, Vector 26)** with single-shot masking and **100 Hz DUART timer (`IRQ3`)** cooldown re-arming to toggle the on-board **Red DUART LED (`OP3`)** at 1 Hz and maintain a shared 32-bit hardware tick counter at **`0x000003F4` (`RTC_IRQ_CNT`)**.
  * Reads and updates persistent boot preferences stored in **DS1307 battery-backed NVRAM (`0x08`–`0x1F`)** with CRC-8 verification (`boot_nvram`), offering a 2-second interactive override for Xosera display mode (`[0-4]`) and boot target (`[S] Shell`, `[M] Memmon`, `[C] Custom`).
* **Interactive 68000/68030 Monitor (`memmon`):**
  * Safe bus-error-protected memory reads/writes (`rb`/`rw`/`rl`, `wb`/`ww`/`wl`) and hex/ASCII dumps (`db`/`dw`/`dl`) where unmapped bus faults display as `XX`.
  * Live Xosera text mode switcher (`mode [1-4]`) supporting **`80×30`** (`640×480` 8×16), **`106×30`** (`848×480` 8×16), **`80×60`** (`640×480` 8×8), and **`106×60`** (`848×480` 8×8).
  * Persistent boot configuration editor (`bootcfg`) to inspect or modify DS1307 NVRAM defaults (`mode`, `boot`, `file`, `auto`, `reset`) directly from `030>`.
  * Interactive single-line assembler (`asm`), binary-search symbol table (`sym`, `dis`, `bp`, `go`), `TRAP #12` breakpoints, and 68030 `SR.T1` single-stepping (`s`).
  * FAT32 SD card storage (`load`, `save`) and Columbia **E-Kermit 1.6** receiver (`rx [addr]` to RAM, `rxs [addr]` with automatic SD card save), plus `go [addr]` defaulting to the last loaded/staged address.
* **Shared Multi-Bus Data Logger (`logger` & `exptest`):**
  * Uses the resident 1 Hz hardware `RTC_IRQ_CNT` (`0x000003F4`) timer with automatic fallback to `_TIMER_100HZ` (`0x0000040C`) when the `IRQ2` jumper is removed.
  * Persists up to 408 timestamped **DS18B20** temperature, **DS1307** RTC, and **74HCT541** switch records plus the configured period in **24C32 I2C EEPROM**.

## Hardware & Shared Memory Map

| Address | Symbol | Device / Function |
| :--- | :--- | :--- |
| `0x000003F4` | `RTC_IRQ_CNT` | Resident 32-bit 1 Hz RTC `IRQ2` interrupt counter |
| `0x00F0001B` | `DUART_OPCR` | Output Port Config (`0x00` enables GPIO control of `OP3` Red LED) |
| `0x00F0001D` | `DUART_OPR_SET` | Set Output Port bits (`0x08` = `OP3` Red DUART LED ON) |
| `0x00F0001F` | `DUART_OPR_CLR` | Clear Output Port bits (`0x08` = `OP3` Red DUART LED OFF) |
| `0x00F00043` | `PLD1_SER_IO` | Bit-banged I2C (`SDA`/`SCL`) & 1-Wire (`OW_DQ` Pin 23) output |
| `0x00F0004D` | `PLD1_BTN_RD` | Debounced expansion push-button read (Pin 11) |
| `0x00F0004F` | `PLD1_OW_RD` | 1-Wire (`OW_DQ`) & I2C input readback |
| `0x00F00051` | `PAR_IN_A` | 74HCT541 8-bit DIP/toggle switch input port A |
| `0x00F00053` | `PAR_OUT_A` | 74HCT574 8-bit LED latch output port A |
| `0x00F00055` | `PAR_IN_B` | 74HCT541 8-bit input port B |
| `0x00F00057` | `PAR_OUT_B` | 74HCT574 8-bit output port B |

## DS1307 Boot NVRAM Layout (`0x08`–`0x1F`)

| Register | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0x08`–`0x09` | 2 B | `magic` | `'R', 'B'` (`0x52, 0x42`) valid signature |
| `0x0A` | 1 B | `vid_mode` | `'0'`–`'4'` Xosera boot mode (`'0'`=Serial, `'1'`=80×30, `'2'`=106×30, `'3'`=80×60, `'4'`=106×60) |
| `0x0B` | 1 B | `boot_sel` | `'S'` (`/SHELL.BIN`), `'M'` (`/MEMMON.BIN`), or `'C'` (Custom file) |
| `0x0C` | 1 B | `auto_save` | `1` = remember last interactive boot choice, `0` = locked default |
| `0x0D`–`0x1E` | 18 B | `custom_bin` | Null-terminated uppercase path (e.g. `"/EXPTEST.BIN"`) |
| `0x1F` | 1 B | `crc8` | CRC-8 (`poly 0x07, init 0x5A`) over `0x08`–`0x1E` |

# rosco_m68k Classic v2 (68030) ATF22V10C Bus Bridge, I2C, 1-Wire & IRQ Expansion System
## Comprehensive Technical Reference (Revision 25)

This document compiles the hardware-verified programmable logic equations, **JP3 (Revision 2)** expansion wiring blueprints, conflict-free memory-mapped register layout, and modular C firmware diagnostic suite (`memmon`) for an asynchronous, 68030-compatible **I2C**, **Dallas 1-Wire**, and **Autovectored Interrupt (`IRQ3`)** expansion subsystem on the **rosco_m68k Classic v2 (68030)** with a native 68030 PGA socket.

---

## 1. System Architecture & Address Map

### Preventing Onboard DUART Contention
On the **rosco_m68k Classic v2 (68030)**, the onboard DUART occupies every odd byte address from **`0x00F00001` to `0x00F0003F`** inside the `/IOSEL` space (`$F00000` block), and the motherboard glue logic generates `/DSACK0` only for that lower 64-byte window.

To eliminate bus contention and support custom peripherals above `0x00F0003F`:
1. **Address Line `A6` Gating:** `A6 = 1` gates the expansion card strictly into **`0x00F00040` and above**, leaving `0x00F00001`–`0x00F0003F` completely untouched for the onboard DUART.
2. **Open-Drain `/DTACK` (`/DSACK0`) Handshake:** Because the motherboard asserts `/BERR` on unacknowledged accesses above `0x00F0003F`, the ATF22V10C asserts `/DTACK` (JP3 Pin 57) low via a **`1N4148` signal diode** (cathode to PLD Pin 19, anode to JP3 Pin 57) only when one of the card's decoded registers is selected.

### Verified Odd-Byte Register Map (`D0–D2` Lower Data Lane)

| Address | Register Name | Access | Hardware Function |
| :--- | :--- | :--- | :--- |
| **`0x00F00043`** | `SERIAL_PORT` | Read / Write | **Write:** Bit 0 = `SDA`, Bit 1 = `SCL`, Bit 2 = `OW_DQ` (1-Wire)<br>**Read:** Bit 0 = `SDA`, Bit 1 = `SCL` |
| **`0x00F0004D`** | `LOCAL_LEDS` | Write-Only | Status Write Address (`MATCH_LEDS`) |
| **`0x00F0004F`** | `LOOP_INPUT` | Read-Only | **Read:** Bit 0 = `SDA_LATCH`, Bit 1 = `OW_DQ` (1-Wire input) |

*(Note: Address lines `A7`–`A18` are undecoded within `/IOSEL`, so this 16-byte register block mirrors at `+0x80` intervals such as `0x00F000C3`–`0x00F000CF`.)*

---

## 2. Programmable Logic Device Configuration (CUPL — Revision 25)

The **ATF22V10C** uses a 7-bit LSB-to-MSB `FIELD` (`io_addr = [!LDS, A1, A2, A3, A4, A5, A6]`) that includes `!LDS` (`A0 = 1`) as Bit 0. This allows direct matching against exact odd-byte hex offsets (`'h'43`, `'h'4D`, `'h'4F`) while placing internal feedback latches (`SDA_LATCH`, `SCL_LATCH`, `OW_LATCH`) onto the high-capacity **12–16 product-term macrocells** (Pins 16–18).

Save as **`rosco_22v10_io.pld`** and compile in WinCUPL with target device **`G22V10`**:

```cupl
Name     rosco_22v10_io ;
PartNo   ATF22V10C ;
Date     2026-11-19 ;
Revision 25 ;
Designer AI Collaborator djrm ;
Company  Open Source ;
Assembly None ;
Location Motherboard JP3 ;
Device   G22V10 ;

/* Inputs: System Bus Control Lines (Pins 1-11, 13) */
PIN 1  = IOSEL;      /* Maps to JP3 Pin 16 (Motherboard IO Select)           */
PIN 2  = A5;         /* Address Line 5                                        */
PIN 3  = A4;         /* Address Line 4                                        */
PIN 4  = LDS;        /* Hardware Lower Data Strobe (Active-Low -> A0 = 1)     */
PIN 5  = A3;         /* Address Line 3                                        */
PIN 6  = A2;         /* Address Line 2                                        */
PIN 7  = A1;         /* Address Line 1                                        */
PIN 8  = AS;         /* Address Strobe (Active Low)                           */
PIN 9  = RW;         /* Read / Write (High = Read, Low = Write)               */
PIN 10 = A6;         /* Address Line 6 (Gates card above DUART F00000-F0003F)*/
PIN 11 = SIGNAL_IN2; /* Direct hardware test input 2                          */
PIN 13 = D2_IN;      /* JP3 Pin 64 (D2 input for 1-Wire write)                */

/* Outputs & Bidirectional Ports (Pins 14-23 = 10 Macrocells) */
PIN 14 = D0;         /* Bidirectional Data line 0 (8 product terms)           */
PIN 15 = D1;         /* Bidirectional Data line 1 (10 product terms)          */
PIN 16 = OW_LATCH;   /* Physical Latch for 1-Wire DS (12 terms - Leave Open)  */
PIN 17 = SCL_LATCH;  /* Physical Latch for I2C SCL   (14 terms - Leave Open)  */
PIN 18 = SDA_LATCH;  /* Physical Latch for I2C SDA   (16 terms - Leave Open)  */
PIN 19 = DSACK0;     /* Open-Drain /DTACK (via 1N4148 diode to JP3 Pin 57)    */
PIN 20 = CARD_CS;    /* Active-Low Master Card Select (14 terms - Leave Open) */
PIN 21 = SDA;        /* Native Open-Drain I2C SDA (+4.7k pullup, 12 terms)    */
PIN 22 = SCL;        /* Native Open-Drain I2C SCL (+4.7k pullup, 10 terms)    */
PIN 23 = OW_DQ;      /* Native Open-Drain 1-Wire DS (to Tiny RTC DS, 8 terms) */

/* Field Definitions: Exact 7-Bit Odd Byte Offset Inside F00000 (!LDS = A0) */
FIELD io_addr = [!LDS, A1, A2, A3, A4, A5, A6];

/* Address Decoding Logic (F00043, F0004D, F0004F) */
BUS_VALID = !IOSEL & !AS;

MATCH_I2C    = BUS_VALID & io_addr:'h'43; /* F00043: I2C (D0..1) + 1-Wire (D2) */
MATCH_LEDS   = BUS_VALID & io_addr:'h'4D; /* F0004D: Status Write              */
MATCH_SINGLE = BUS_VALID & io_addr:'h'4F; /* F0004F: Loopback / 1-Wire Read    */

CARD_CS = !(MATCH_I2C # MATCH_LEDS # MATCH_SINGLE);

/* Single-Product-Term Open-Drain /DSACK0 */
DSACK0.oe = !CARD_CS;
DSACK0    = 'b'0;

/* Port 0 (F00043): I2C (Bits 0..1) + Dedicated 1-Wire (Bit 2) */
WRITE_I2C = MATCH_I2C & !RW;
READ_I2C  = MATCH_I2C & RW;

SDA_LATCH = (D0 & WRITE_I2C) # (SDA_LATCH & !WRITE_I2C);
SCL_LATCH = (D1 & WRITE_I2C) # (SCL_LATCH & !WRITE_I2C);
OW_LATCH  = (D2_IN & WRITE_I2C) # (OW_LATCH & !WRITE_I2C);

/* Single-Product-Term Open-Drain Drivers */
SDA.oe = !SDA_LATCH;
SDA    = 'b'0;

SCL.oe = !SCL_LATCH;
SCL    = 'b'0;

OW_DQ.oe = !OW_LATCH;
OW_DQ    = 'b'0;

/* Port 4 (F0004F): Read On-Chip Loopback / 1-Wire Input Pin */
READ_SINGLE = MATCH_SINGLE & RW;

/* Single-Product-Term Tri-State Data Bus Control (active ONLY on 43 & 4F) */
D0.oe = !CARD_CS & RW & A1;
D1.oe = !CARD_CS & RW & A1;

/* Read back SDA/SCL on F00043, or 1-Wire OW_DQ on F0004F Bit 1 */
D0 = (SDA & READ_I2C) # (SDA_LATCH & READ_SINGLE);
D1 = (SCL & READ_I2C) # (OW_DQ & READ_SINGLE);
```


## 3. Master Hardware Wiring Blueprint (JP3 Revision 2)

### Schematic

![schematic](../../images/hardware_schematic_v2.svg)

### JP3 Expansion Header to ATF22V10C Pin Mapping

| JP3 Pin | JP3 Signal | ATF22V10C Pin | PLD Signal | Notes / External Components |
| :--- | :--- | :--- | :--- | :--- |
| **Pin 2** | `VCC` (+5V) | **Pin 24** | `VCC` | +5V Power Rail (500 mA recommended max) |
| **Pin 6** | `GND` | **Pin 12** | `GND` | System Ground |
| **Pin 16** | `IOS` | **Pin 1** | `IOSEL` | Motherboard I/O Space Select |
| **Pin 9** | `A5` | **Pin 2** | `A5` | Address Line 5 |
| **Pin 7** | `A4` | **Pin 3** | `A4` | Address Line 4 |
| **Pin 32** | `LDS` | **Pin 4** | `LDS` | Lower Data Strobe (`D0–D7`) |
| **Pin 5** | `A3` | **Pin 5** | `A3` | Address Line 3 |
| **Pin 3** | `A2` | **Pin 6** | `A2` | Address Line 2 |
| **Pin 1** | `A1` | **Pin 7** | `A1` | Address Line 1 |
| **Pin 47** | `AS` | **Pin 8** | `AS` | Address Strobe |
| **Pin 59** | `R/W` | **Pin 9** | `RW` | Read / Not Write |
| **Pin 11** | `A6` | **Pin 10** | `A6` | Gates card into `$F00040+` |
| — | — | **Pin 11** | `SIGNAL_IN2` | Spare Input (leave open or tie to GND) |
| **Pin 64** | `D2` | **Pin 13** | `D2_IN` | Data Bit 2 input for 1-Wire write (`0x04`) |
| **Pin 61** | `D0` | **Pin 14** | `D0` | Bidirectional Data Bit 0 |
| **Pin 63** | `D1` | **Pin 15** | `D1` | Bidirectional Data Bit 1 |
| — | — | **Pin 16** | `OW_LATCH` | Internal Latch Node (**Leave Unconnected**) |
| — | — | **Pin 17** | `SCL_LATCH` | Internal Latch Node (**Leave Unconnected**) |
| — | — | **Pin 18** | `SDA_LATCH` | Internal Latch Node (**Leave Unconnected**) |
| **Pin 57** | `DTACK` | **Pin 19** | `DSACK0` | Via **`1N4148` diode** (cathode on Pin 19) |
| — | — | **Pin 20** | `CARD_CS` | Internal Select Node (**Leave Unconnected**) |
| — | — | **Pin 21** | `SDA` | **I2C SDA** + **4.7 kΩ pull-up to +5V** |
| — | — | **Pin 22** | `SCL` | **I2C SCL** + **4.7 kΩ pull-up to +5V** |
| — | — | **Pin 23** | `OW_DQ` | **1-Wire DS** + **4.7 kΩ pull-up to +5V** |

---

### Tiny RTC Module Multi-Protocol Connections

All three chips on the Tiny RTC module connect cleanly with zero protocol overlap:

1. **I2C Bus (`0x00F00043` Bits 0 & 1 — `DS1307` at `0x68` & `24C32` at `0x50`):**
   * Tiny RTC **`SDA`** → ATF22V10C **Pin 21** + **4.7 kΩ pull-up** to `+5V`.
   * Tiny RTC **`SCL`** → ATF22V10C **Pin 22** + **4.7 kΩ pull-up** to `+5V`.
2. **Dallas 1-Wire Bus (`0x00F00043` Bit 2 Write / `0x00F0004F` Bit 1 Read — `DS18B20`):**
   * Tiny RTC **`DS`** (with `DS18B20` `VCC` tied to `+5V`) → ATF22V10C **Pin 23** + **4.7 kΩ pull-up** to `+5V`.
3. **Hardware Interrupt Line (`IRQ3` — Vector 27 at `VBR + 0x6C`):**
   * Tiny RTC **`SQ`** (`DS1307` open-drain `SQW/OUT` Pin 7) → **2-pin isolation jumper** → **JP3 Pin 14 (`IRQ3`)** *(motherboard includes a built-in 4.7 kΩ pull-up)*.

### Hardware Safeguards
* **`/DTACK` Diode Isolation:** The `1N4148` diode on Pin 19 prevents the ATF22V10C from fighting the motherboard's `/DTACK` driver during reset and RAM/ROM cycles.
* **`IRQ3` Isolation Jumper:** Because the DS1307 defaults to `Control Reg 0x07 = 0x00` (`OUT = 0`, pulling `SQ` low) if its backup coin cell ever drains, keeping a physical jumper in series with **JP3 Pin 14** ensures the system can always boot cleanly before software sets `0x07 = 0x80` (`OUT = 1`, `Hi-Z`).
## 4. Modular `memmon` 68030 Hardware Monitor Architecture

The diagnostic suite is built against the `rosco_m68k` SDK (`easy68k` + `machine` libraries) and organized into five modular source pairs compiled cleanly under `-Wall -Wextra -Werror -pedantic`:

* **`bus.h` / `bus.c`:**
  * 68030 `CACR` Data Cache enable/disable/flush controls (`toggle_data_cache`, `flush_caches`).
  * Vector 2 (`VBR + 0x08`) **68030 Bus Error (`BERR`) ISR** (`berr_handler`) that discards variable-length 68030 Format `$A`/`$B` bus fault stack frames and returns `false` on unmapped addresses without hanging the CPU.
* **`term.h` / `term.c`:**
  * Serial terminal hex formatting (`print_hex8/16/32`) and whitespace-tolerant hex parser (`parse_hex`).
* **`i2c.h` / `i2c.c`:**
  * Standard-mode (~100 kHz) bit-banged I2C master driver targeting `0x00F00043` (`i2c_start`, `i2c_stop`, `i2c_write_byte`, `i2c_read_byte`) while keeping `OW_BIT` (`0x04`) released high.
  * Diagnostic commands (`cmd_pldtest`, `cmd_i2cscan`, `cmd_i2cr`, `cmd_i2cw`, `cmd_rtc`, and `cmd_ee24` with 5 ms ACK polling).
* **`onewire.h` / `onewire.c`:**
  * Direct-pointer (`volatile uint8_t *`) microsecond-accurate Dallas 1-Wire master driver (`ow_reset`, `ow_write_byte`, `ow_read_byte`, `ow_crc8`) avoiding VBR exception setup overhead inside bit loops.
  * Commands `cmd_temp` (12-bit DS18B20 temperature conversion) and `cmd_owid` (64-bit ROM ID + Dallas CRC-8 verification).
* **`irq.h` / `irq.c`:**
  * 68030 Autovector & Spurious Interrupt (`VBR`) test harness (`cmd_irqtest`) using pure 68k assembly ISR (`irq_test_isr`) with level-masking (`ori.w #0x0600, (%sp)`) to prevent level-triggered interrupt storms on 1 Hz DS1307 `SQW` pulses.
* **`memmon.c`:**
  * Interactive `030>` command dispatcher built on `easy68k` (`e68Print`, `e68ReadlnStr`) and `<machine.h>` (`mcCheckchar`, `mcReadchar`).

### Command Quick Reference

| Command | Description | Example |
| :--- | :--- | :--- |
| `rb` / `rw` / `rl <addr>` | Safe 8/16/32-bit read (`BERR` protected) | `rb f00043` |
| `wb` / `ww` / `wl <addr> <val>` | Safe 8/16/32-bit write (`BERR` protected) | `wb f00043 07` |
| `db` / `dw` / `dl [addr] [len]` | Hex + ASCII dump (`XX` = `BERR`) | `db f00000 60` |
| `lb` / `lw` / `ll <addr>` | Continuous read loop (oscilloscope trigger) | `lb f0004f` |
| `sb` / `sw` / `sl <addr> <val>` | Continuous write loop (oscilloscope trigger) | `sb f00043 03` |
| `scan <start> <end> [step]` | Sweep bus for active `/DTACK` addresses | `scan f00040 f00050 1` |
| `watch <addr>` | Monitor byte and print live hex/binary changes | `watch f0004f` |
| `bits <addr> [init]` | Interactive keyboard `0`–`7` bit toggler | `bits f00043` |
| `blink <addr> [hex_ms]` | Toggle `0x55`/`0xAA` at calibrated ms intervals | `blink f0004d fa` |
| `test <addr> <len>` | Walking-1/0 & address-in-address RAM test | `test 100000 1000` |
| `pldtest` | Verify I2C pull-ups and card bus response | `pldtest` |
| `i2cscan` | Scan 7-bit I2C addresses (`0x08`–`0x77`) | `i2cscan` |
| `i2cr <dev> <reg> [n]` | Read `n` bytes from an 8-bit I2C register | `i2cr 68 00 7` |
| `i2cw <dev> <reg> <val>` | Write 1 byte to an 8-bit I2C register | `i2cw 68 07 10` |
| `rtc [YY MM DD HH MM SS]` | Read or set DS1307 RTC (`0x68`) in BCD | `rtc 26 11 19 14 08 00` |
| `ee24 <addr16> [val]` | Read 16 bytes or write 1 byte to 24C32 (`0x50`) | `ee24 0100 a5` |
| `temp` | Read DS18B20 temperature (`0.1 °C` resolution) | `temp` |
| `owid` | Read 64-bit Dallas 1-Wire ROM ID & verify CRC-8 | `owid` |
| `irqtest [2\|3\|5\|6]` | Test JP3 IRQ line with DS1307 1 Hz `SQW` pulse | `irqtest 3` |
| `c` / `f` / `cls` / `q` / `?` | Toggle D-Cache / Flush Caches / Clear / Quit / Help | `c` |
| `load <file> [addr]` | Load a binary/ROM file from SD card into RAM without executing (default `0x00028000`) |
| `dis [addr] [lines]` | Disassemble 68000/68030 instructions safely across mapped memory |
| `go [addr]` | Flush caches and call code at `addr` (default `0x00E10000`) |
| `partest [ms]` | Walking-1 output sweep (`74HCT574` @ `$F00053`) & live input monitor (`74HCT541` @ `$F00051`) |
