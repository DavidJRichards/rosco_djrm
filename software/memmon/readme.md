# rosco_m68k Classic v2 (68030) Monitor & Expansion Suite

An interactive 68000/68030 machine-code monitor, single-line assembler, symbol-aware disassembler, software/hardware debugger, Xosera display mode switcher, E-Kermit receiver, and multi-bus data logger for the **rosco_m68k Classic v2 (68030)** with dual-PLD I/O and parallel expansion hardware.

## Features

* **Interactive 68000/68030 Monitor (`memmon`):**
  * Safe bus-error-protected memory reads/writes (`rb`/`rw`/`rl`, `wb`/`ww`/`wl`) and hex/ASCII dumps (`db`/`dw`/`dl`) where unmapped bus faults display as `XX` instead of halting.
  * Oscilloscope read/write loop generators (`lb`/`lw`/`ll`, `sb`/`sw`/`sl`), destructive memory tester (`test`), bus scanner (`scan`), and interactive bit toggler (`bits`).
  * 68030 Instruction & Data cache control (`c` / `f`).
* **Live Xosera Display Mode Switcher (`mode [1-4]`):**
  * Switch dynamically between **`80×30`** (`640×480` 8×16), **`106×30`** (`848×480` 8×16), **`80×60`** (`640×480` 8×8), and **`106×60`** (`848×480` 8×8) text modes directly from `030>` (or via interactive menu when called with no argument), updating both Xosera hardware registers and firmware `xosera_ansiterm` row/column limits.
* **Interactive Single-Line Assembler (`asm`):**
  * Assembles 68000/68030 instructions directly into RAM at any address or symbol (`asm [addr|sym]`) with immediate disassembly verification, automatic symbol resolution (`PAR_OUT_A`, `PLD1_SER_IO`, etc.), branch displacement calculation, and automatic cache flush on exit.
* **Unified Symbol Table (`symbols.h` / `symbols.c`):**
  * Single sorted lookup table (`O(log N)` address search, case-insensitive name search) shared across `dis`, `asm`, `bp`, `db`/`dw`/`dl`, `go`, and `sym [filter]`.
* **68030 Debugger (`bp`, `bc`, `reg`, `s`, `c`):**
  * Software breakpoints via **`TRAP #12`** (Vector 44, `0x000000B0`), preserving firmware `TRAP #13` (SD/SPI), `TRAP #14` (EFP), and `TRAP #15` (`libeasy68k` console I/O).
  * True 68030 hardware Trace-bit (`SR.T1`) single-stepping (`s`) and full register inspection/modification (`reg`).
* **SD Card Storage & E-Kermit Serial Receiver (`load`, `save`, `rx`):**
  * Load flat binaries from FAT32 SD card (`load <file> [addr]`), save any memory region to SD (`save <file> <start> <end|+len>`), and receive binary files over serial into RAM using Columbia **E-Kermit 1.6** (`rx [addr]`).
* **VT100 Line Editor & Command History (`mon_readline`):**
  * Bounded serial input with `Left`/`Right` cursor editing, `Home`/`End` (`Ctrl+A`/`Ctrl+E`), `Ctrl+U` clear line, and an 8-command `Up`/`Down` history buffer.
* **Shared Multi-Bus Data Logger (`logger` & `exptest`):**
  * Auto-calibrates CPU delay loops (`rdelay_calibrate()`) for both **8 MHz** and **16 MHz** oscillators.
  * Shares a unified 24C32 I2C EEPROM log driver (`rosco_log.h` / `rosco_log.c`) across `memmon` (`logger`) and standalone `exptest`, persisting up to 408 timestamped **DS18B20** temperature, **DS1307** RTC, and **74HCT541** switch records plus the configured timer period across reboots and program switches.

### Serial Console Redirection (`con serial` / `con vga`)
* **Xosera Graphics Debugging:** On Firmware v2.42 (`hugerom`), Easy68k (`TRAP #15`) and console output vectors default to Xosera XANSI on the VGA monitor. Running `con serial` intercepts `TRAP #15` output tasks (`0`, `1`, `6`, `13`, `14`) and `_EFP_PRINT` / `_EFP_PRINTLN` / `_EFP_PRINTCHAR` to stream all `memmon` prompts, register dumps, and breakpoint traces directly to DUART Channel A (`115200 bps` serial) while leaving the Xosera VGA display completely undisturbed.
* **Clean Restoration:** Running `con vga` (or exiting `memmon` with `q`) restores the original firmware vectors.
* **Source Files:** Implemented in `serial_con.c` and `serial_con.h`.

## Expansion Hardware Memory Map

| Address | Symbol | Device / Function |
| :--- | :--- | :--- |
| `0x00F00043` | `PLD1_SER_IO` | Bit-banged I2C (`SDA`/`SCL`) & 1-Wire (`OW_DQ` Pin 23) output |
| `0x00F0004D` | `PLD1_BTN_RD` | Debounced expansion push-button read (Pin 11) |
| `0x00F0004F` | `PLD1_OW_RD` | 1-Wire (`OW_DQ`) & I2C input readback |
| `0x00F00051` | `PAR_IN_A` | 74HCT541 8-bit DIP/toggle switch input port A |
| `0x00F00053` | `PAR_OUT_A` | 74HCT574 8-bit LED latch output port A |
| `0x00F00055` | `PAR_IN_B` | 74HCT541 8-bit input port B |
| `0x00F00057` | `PAR_OUT_B` | 74HCT574 8-bit output port B |

## Building & Uploading

```bash
cd software/memmon
make clean && make
make upload term
```

# memmon Debugger, Assembler & Logger Reference

## Terminal Line Editing (`mon_readline`)

Available at the `030>`, `asm`, and `bp>` prompts:

| Key / Shortcut | Action |
| :--- | :--- |
| `Left` / `Right` | Move cursor within the current line |
| `Up` / `Down` | Cycle through the last 8 commands |
| `Home` / `Ctrl+A` | Jump to start of line |
| `End` / `Ctrl+E` | Jump to end of line |
| `Backspace` / `Delete` | Delete character before or at cursor |
| `Ctrl+U` | Clear entire input line |

---

## Interactive Assembler (`asm`)

Enter interactive assembly mode at any RAM address (default `0x00200000`):

```text
030> asm 0x200000
00200000: move.b #0x55, PAR_OUT_A
  00200000: 13FC 0055 00F0 0053    move.b    #$55,PAR_OUT_A
00200008: rts
  00200008: 4E75                   rts
0020000A: .
```

* Accepts hardware symbol names directly (`PAR_OUT_A`, `PAR_IN_A`, `PLD1_SER_IO`, etc.).
* Automatically flushes the 68030 Instruction & Data caches on exit.
* Enter `.` or an empty line to return to `030>`.

---

## Breakpoints & Single-Stepping (`TRAP #12`)

`memmon` uses **`TRAP #12` (Vector 44, `0x000000B0`, opcode `0x4E4C`)** for software breakpoints so firmware `TRAP #13` (SD/SPI), `TRAP #14` (system EFP), and `TRAP #15` (`libeasy68k` I/O) remain undisturbed.

| Command | Description |
| :--- | :--- |
| `bp <addr>` | Patch a `TRAP #12` breakpoint at `<addr>` (up to 8 active breakpoints) |
| `bp` | List all active breakpoints and their original opcodes |
| `bc <addr>` | Restore original opcode and remove breakpoint at `<addr>` |
| `bc` | Clear all active breakpoints |
| `go [addr]` | Execute code at `[addr]` (default `0x00E10000`) |

### Breakpoint Prompt (`bp>`)

When execution hits a breakpoint or completes a single-step:

| Command | Action |
| :--- | :--- |
| `s` | Single-step one instruction using 68030 hardware Trace (`SR.T1`) |
| `c` | Continue normal execution |
| `reg [r] [val]` | View all 68030 registers (`D0–D7`, `A0–A7`, `PC`, `USP`, `SR`, `CACR`, `VBR`) or modify one |
| `dis [addr] [n]` | Disassemble `n` instructions |
| `db` / `dl` | Inspect memory bytes or longwords |
| `q` | Abort target execution and return to `030>` |

---

## SD Card Storage (`load` & `save`)

| Command | Description |
| :--- | :--- |
| `load <file> [addr]` | Load binary file from FAT32 SD card to RAM (default `0x00028000`) |
| `save <file> <start> <end\|+len>` | Save memory range (`start..end` inclusive or `+byte_len`) to SD card |

**Example round-trip workflow:**
```text
030> save myprog.bin 0x200000 +0x20
030> load myprog.bin 0x200100
030> dis 0x200100 6
```

---

## Multi-Bus Data Logger (`logger`)

Launches the interactive data logger using the **DS18B20** (1-Wire), **DS1307** (I2C RTC + 1 Hz `IRQ2`), **24C32** (I2C EEPROM, 408 slots), and **74HCT541/574** Parallel Ports:

```text
030> logger
```

| Key | Function |
| :--- | :--- |
| `m` / `Space` | Capture manual sample immediately |
| `+` / `-` | Increase or decrease periodic timer interval by 5 seconds |
| `p` | Cycle preset intervals (`2s`, `5s`, `10s`, `30s`, `60s`, `300s`) |
| `l` | Toggle Port A LEDs between **Switch Mirror** and **Record Count** |
| `s` | Toggle automatic logging on DIP/toggle switch change |
| `d` | Dump stored 24C32 EEPROM records to console |
| `e` | Export stored records in CSV format |
| `c` | Clear EEPROM record counter (`0 / 408`) |
| `q` | Disable `IRQ2` and return to `030>` |



## 1. System Architecture & Address Map

### Preventing Onboard DUART Contention
On the **rosco_m68k Pro**, the onboard DUART occupies every odd byte address from **`0x00F00001` to `0x00F0003F`** inside the `/IOSEL` space (`$F00000` block), and the motherboard glue logic generates `/DSACK0` only for that lower 64-byte window.

To eliminate bus contention and support custom peripherals above `0x00F0003F`:
1. **Address Line `A6` Gating:** `A6 = 1` gates the expansion card strictly into **`0x00F00040` and above**, leaving `0x00F00001`–`0x00F0003F` completely untouched for the onboard DUART.
2. **Open-Drain `/DTACK` (`/DSACK0`) Handshake:** Because the motherboard asserts `/BERR` on unacknowledged accesses above `0x00F0003F`, the ATF22V10C asserts `/DTACK` (JP3 Pin 57) low via a **`1N4148` signal diode** (cathode to PLD Pin 19, anode to JP3 Pin 57) only when one of the five decoded card registers is selected.

## Expansion Hardware Memory Map

| Address | Symbol | Device / Function |
| :--- | :--- | :--- |
| `0x00F00043` | `PLD1_SER_IO` | Bit-banged I2C (`SDA`/`SCL`) & 1-Wire (`OW_DQ` Pin 23) output |
| `0x00F0004D` | `PLD1_BTN_RD` | Debounced expansion push-button read (Pin 11) |
| `0x00F0004F` | `PLD1_OW_RD` | 1-Wire (`OW_DQ`) & I2C input readback |
| `0x00F00051` | `PAR_IN_A` | 74HCT541 8-bit DIP/toggle switch input port A |
| `0x00F00053` | `PAR_OUT_A` | 74HCT574 8-bit LED latch output port A |
| `0x00F00055` | `PAR_IN_B` | 74HCT541 8-bit input port B |
| `0x00F00057` | `PAR_OUT_B` | 74HCT574 8-bit output port B |
*(Note: Address lines `A7`–`A18` are undecoded within `/IOSEL`, so this 16-byte register block repeats at `+0x80` intervals such as `0x00F000C3`–`0x00F000CF`.)*

---

## 2. Programmable Logic Device Configuration (CUPL — Revision 20)

The **ATF22V10C** uses direct boolean product terms (avoiding WinCUPL `FIELD` bit-ordering quirks) and consolidates all five port match terms into an active-low **`CARD_CS`** macrocell (Pin 20). This guarantees every tri-state Output Enable (`.oe`) equation uses **a single product term**, fitting all 10 macrocells cleanly.

Save as **`rosco_22v10_io.pld`** and compile in WinCUPL with target device **`G22V10`**:

```cupl
Name     rosco_22v10_io ;
PartNo   ATF22V10C ;
Date     2026-11-18 ;
Revision 20 ;
Designer AI Collaborator djrm ;
Company  Open Source ;
Assembly None ;
Location Motherboard JP3 ;
Device   G22V10 ;

/* Inputs: System Bus Control Lines (Pins 1-11) */
PIN 1  = IOSEL;      /* Maps to JP3 Pin 16 (Motherboard IO Select)           */
PIN 2  = A5;         /* Address Line 5                                        */
PIN 3  = A4;         /* Address Line 4                                        */
PIN 4  = LDS;        /* Hardware Lower Data Strobe (Active-Low)               */
PIN 5  = A3;         /* Address Line 3                                        */
PIN 6  = A2;         /* Address Line 2                                        */
PIN 7  = A1;         /* Address Line 1                                        */
PIN 8  = AS;         /* Address Strobe (Active Low)                           */
PIN 9  = RW;         /* Read / Write (High = Read, Low = Write)               */
PIN 10 = A6;         /* Address Line 6 (Gates card above DUART F00000-F0003F)*/
PIN 11 = SIGNAL_IN2; /* Direct hardware test input 2                          */

/* Outputs & Bidirectional Ports (Pins 14-23 = 10 Macrocells) */
PIN 14 = D0;         /* True Bidirectional Data line 0                        */
PIN 15 = D1;         /* True Bidirectional Data line 1                        */
PIN 16 = SCL_LATCH;  /* Physical Macrocell Feedback for I2C SCL (also SCL LED)*/
PIN 17 = SDA_LATCH;  /* Physical Macrocell Feedback for I2C SDA (also SDA LED)*/
PIN 18 = SDA;        /* Native Open-Drain Bidirectional I2C SDA (+4.7k pullup)*/
PIN 19 = DSACK0;     /* Open-Drain /DTACK (via 1N4148 diode to JP3 Pin 57)    */
PIN 20 = CARD_CS;    /* Active-Low Master Card Select Node (Leave Unconnected)*/
PIN 21 = SCL;        /* Native Open-Drain Bidirectional I2C SCL (+4.7k pullup)*/
PIN 22 = BUFFER_OE;  /* Active-Low Read Enable output for 74HCT541            */
PIN 23 = LATCH_STRB; /* Active-Low Write Clock output for 74HCT574            */

/* Address Decoding Logic (\$F00040+ Odd Byte Lane) */
IO_BLOCK = !IOSEL & !AS & !LDS & A6;

/* I2C Register at \$F00043 (A5=0, A4=0, A3=0, A2=0, A1=1) */
MATCH_I2C = IO_BLOCK & !A5 & !A4 & !A3 & !A2 & A1;

/* Parallel I/O Ports at F00049, F0004B, F0004D, F0004F */
BASE_ADDR    = IO_BLOCK & !A5 & !A4 & A3;
MATCH_BUF    = BASE_ADDR & !A2 & !A1; /* Mapped Address: \$F00049 */
MATCH_LAT    = BASE_ADDR & !A2 &  A1; /* Mapped Address: \$F0004B */
MATCH_LEDS   = BASE_ADDR &  A2 & !A1; /* Mapped Address: \$F0004D */
MATCH_SINGLE = BASE_ADDR &  A2 &  A1; /* Mapped Address: \$F0004F */

CARD_CS = !(MATCH_I2C # MATCH_BUF # MATCH_LAT # MATCH_LEDS # MATCH_SINGLE);

DSACK0.oe = !CARD_CS;
DSACK0    = 'b'0;

WRITE_I2C = MATCH_I2C & !RW;
READ_I2C  = MATCH_I2C & RW;

SDA_LATCH = (D0 & WRITE_I2C) # (SDA_LATCH & !WRITE_I2C);
SCL_LATCH = (D1 & WRITE_I2C) # (SCL_LATCH & !WRITE_I2C);

SDA.oe = !SDA_LATCH;
SDA    = 'b'0;

SCL.oe = !SCL_LATCH;
SCL    = 'b'0;

BUFFER_OE  = !(MATCH_BUF & RW);
LATCH_STRB = !(MATCH_LAT & !RW);
WRITE_LEDS = MATCH_LEDS & !RW;
READ_SINGLE = MATCH_SINGLE & RW;

D0.oe = !CARD_CS & RW & A1;
D1.oe = !CARD_CS & RW & A1;

D0 = (SDA & READ_I2C) # (SDA_LATCH & READ_SINGLE);
D1 = (SCL & READ_I2C) # (SIGNAL_IN2 & READ_SINGLE);
```
## 3. Master Hardware Wiring Blueprint (JP3 Revision 2)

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
| — | — | **Pin 11** | `SIGNAL_IN2` | Test Input 2 (optional jumper to Pin 16) |
| **Pin 61** | `D0` | **Pin 14** | `D0` | Bidirectional Data Bit 0 |
| **Pin 63** | `D1` | **Pin 15** | `D1` | Bidirectional Data Bit 1 |
| — | — | **Pin 16** | `SCL_LATCH` | Optional SCL Activity LED (+ 1 kΩ to GND) |
| — | — | **Pin 17** | `SDA_LATCH` | Optional SDA / Status LED (+ 1 kΩ to GND) |
| — | — | **Pin 18** | `SDA` | **I2C SDA** + **4.7 kΩ pull-up to +5V** |
| **Pin 57** | `DTACK` | **Pin 19** | `DSACK0` | Via **`1N4148` diode** (cathode on Pin 19) |
| — | — | **Pin 20** | `CARD_CS` | **Leave unconnected (internal logic node)** |
| — | — | **Pin 21** | `SCL` | **I2C SCL** + **4.7 kΩ pull-up to +5V** |
| — | — | **Pin 22** | `BUFFER_OE` | To `74HCT541` Pin 19 (`/G2`) |
| — | — | **Pin 23** | `LATCH_STRB` | To `74HCT574` Pin 11 (`CLK`) |

### External Bus Peripherals & I2C Slaves

* **`74HCT541` (8-Bit Input Buffer at `0x00F00049`):**
  * Pin 1 (`/G1`) → `GND`, Pin 19 (`/G2`) → ATF22V10C Pin 22 (`BUFFER_OE`).
  * Inputs `Pins 2..9` ← External switches/signals.
  * Outputs `Pins 11..18` → JP3 `D0..D7` (`Pins 61, 63, 64, 62, 60, 58, 56, 54`).
* **`74HCT574` (8-Bit Output Latch at `0x00F0004B`):**
  * Pin 1 (`/OE`) → `GND`, Pin 11 (`CLK`) → ATF22V10C Pin 23 (`LATCH_STRB`).
  * Inputs `Pins 2..9` ← JP3 `D0..D7`.
  * Outputs `Pins 12..19` → External output loads/LEDs.
* **I2C Bus (`0x00F00043`) — Verified with Tiny RTC Module:**
  * `SDA` (Pin 18 + 4.7 kΩ pull-up) and `SCL` (Pin 21 + 4.7 kΩ pull-up) wired to **24C32 4 KB EEPROM (`0x50`)** and **DS1307 RTC (`0x68`)**.
## 4. Modular `memmon` 68030 Hardware Monitor Architecture

The diagnostic utility is built against the `rosco_m68k` SDK (`easy68k` + `machine` libraries) and split into four modular components so `software.mk` compiles and links cleanly under `-Wall -Wextra -Werror -pedantic`:

* **`bus.h` / `bus.c`:**
  * 68030 `CACR` Data Cache enable/disable/flush controls (`toggle_data_cache`, `flush_caches`).
  * Vector 2 (`VBR + 0x08`) **68030 Bus Error (`BERR`) ISR** (`berr_handler`) that discards variable-length 68030 Format `$A`/`$B` bus fault stack frames and returns `false` on unmapped addresses without hanging the CPU.
* **`term.h` / `term.c`:**
  * Serial terminal hex formatting (`print_hex8/16/32`) and whitespace-tolerant hex parser (`parse_hex`).
* **`i2c.h` / `i2c.c`:**
  * Standard-mode (~100 kHz) bit-banged I2C master driver targeting `0x00F00043` (`i2c_start`, `i2c_stop`, `i2c_write_byte`, `i2c_read_byte`).
  * Automated diagnostic routines (`cmd_pldtest`, `cmd_i2cscan`, `cmd_i2cr`, `cmd_i2cw`, `cmd_rtc`, and `cmd_ee24` with 5 ms ACK polling).
* **`memmon.c`:**
  * Interactive `030>` command shell built on `easy68k` (`e68Print`, `e68ReadlnStr`) and `<machine.h>` (`mcCheckchar`, `mcReadchar`).

### Command Quick Reference

| Command | Description | Example |
| :--- | :--- | :--- |
| `rb` / `rw` / `rl <addr>` | Safe 8/16/32-bit read (`BERR` protected) | `rb f00043` |
| `wb` / `ww` / `wl <addr> <val>` | Safe 8/16/32-bit write (`BERR` protected) | `wb f0004b 55` |
| `db` / `dw` / `dl [addr] [len]` | Hex + ASCII dump (`XX` = `BERR`) | `db f00000 60` |
| `lb` / `lw` / `ll <addr>` | Continuous read loop (oscilloscope trigger) | `lb f00049` |
| `sb` / `sw` / `sl <addr> <val>` | Continuous write loop (oscilloscope trigger) | `sb f0004b aa` |
| `scan <start> <end> [step]` | Sweep bus for active `/DTACK` addresses | `scan f00040 f00050 1` |
| `watch <addr>` | Monitor byte and print live hex/binary changes | `watch f00049` |
| `bits <addr> [init]` | Interactive keyboard `0`–`7` bit toggler | `bits f0004b` |
| `blink <addr> [hex_ms]` | Toggle `0x55`/`0xAA` at calibrated ms intervals | `blink f0004d fa` |
| `test <addr> <len>` | Walking-1/0 & address-in-address RAM test | `test 100000 1000` |
| `pldtest` | Verify I2C pull-ups, `74HCT574`, and `74HCT541` | `pldtest` |
| `i2cscan` | Scan 7-bit I2C addresses (`0x08`–`0x77`) | `i2cscan` |
| `i2cr <dev> <reg> [n]` | Read `n` bytes from an 8-bit I2C register | `i2cr 68 00 7` |
| `i2cw <dev> <reg> <val>` | Write 1 byte to an 8-bit I2C register | `i2cw 68 00 00` |
| `rtc [YY MM DD HH MM SS]` | Read or set DS1307 RTC (`0x68`) in BCD | `rtc 26 11 18 22 21 30` |
| `ee24 <addr16> [val]` | Read 16 bytes or write 1 byte to 24C32 (`0x50`) | `ee24 0100 a5` |
| `c` / `f` / `cls` / `q` / `?` | Toggle D-Cache / Flush Caches / Clear / Quit / Help | `c` |
| `load <file> [addr]` | Load a binary/ROM file from SD card into RAM without executing (default `0x00028000`) |
| `dis [addr] [lines]` | Disassemble 68000/68030 instructions safely across mapped memory |
| `go [addr]` | Flush caches and call code at `addr` (default `0x00E10000`) |
| `partest [ms]` | Walking-1 output sweep (`74HCT574` @ `$F00053`) & live input monitor (`74HCT541` @ `$F00051`) |
| `con [serial\|vga]` | Route `memmon` console output to DUART Channel A (`serial`) or restore Xosera VGA (`vga`) |
## Recent Updates

### Monitor & Code Execution Tools
* **SD Card File Loader (`load <file> [addr]`):** Mounts FAT32 SD media via `libsdfat` and loads flat binary or ROM images into RAM (defaulting to `0x00028000`) without executing them, flushes the 68030 instruction/data caches, and enforces dynamic RAM ceiling protection above the live stack and resident TSRs.
* **Interactive 68000/68030 Disassembler (`dis [addr] [lines]`):** Disassembles instructions in place from RAM or ROM using bus-error-safe 16-bit fetches (`safe_read16`), allowing full inspection of loaded images (such as EmuTOS builds) right up to unmapped memory boundaries.
* **Subroutine Execution (`go [addr]`):** Flushes the 68030 caches, verifies bus presence and even address alignment, and calls code at the target address (defaulting to `0x00E10000`) with clean `RTS` return support back to the `030>` prompt.
* **Flexible Number Parser:** Supports default hexadecimal input (`300000`), standard hex prefixes (`0x300000`, `$F00053`), and explicit decimal prefixes (`#512`, `0d250`) across all commands.

### Dual-PLD Parallel I/O Expansion (`partest`)
* **PLD #1 (`rosco_22v10_io` Rev 27) & PLD #2 (`rosco_22v10_par` Rev 01):** Daisy-chains `/CARD_CS` and open-drain `/DSACK0` to decode two 8-bit parallel port pairs alongside the existing I2C, 1-Wire, and `/IRQ2` hardware:
  * **Port A:** `74HCT541 #1` 8-bit input buffer at `0x00F00051` and `74HCT574 #1` 8-bit output latch at `0x00F00053`
  * **Port B:** `74HCT541 #2` 8-bit input buffer at `0x00F00055` and `74HCT574 #2` 8-bit output latch at `0x00F00057`
* **Parallel Port Verification (`partest [ms]`):** Runs an 8-bit walking-1 output sweep on `0x00F00053` with automatic loopback detection against `0x00F00051`, followed by a real-time hex + binary input monitor.
* **Shared `rosco_hw/` Driver Library:** Centralizes `rosco_parallel`, `rosco_i2c`, `rosco_rtc_ee`, `rosco_ds18b20`, `rosco_io_irq`, and `_TIMER_100HZ`-calibrated `rosco_delay` drivers across both `memmon` and `exptest`, with graceful `BERR` detection when the expansion board is unplugged.
