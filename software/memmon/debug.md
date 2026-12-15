# memmon Debugger, Assembler & Hardware Diagnostics Guide

A complete reference for debugging, assembling, inspecting memory, and testing expansion peripherals on the **rosco_m68k Classic v2 (MC68030)** using **`memmon`**.

---

## 1. Architecture & Exception Vector Safety

`memmon` runs in **68030 Supervisor Mode** and hooks specific CPU exception vectors while preserving firmware services:

| Vector | Address | Exception | `memmon` Usage |
| :--- | :--- | :--- | :--- |
| **2** | `0x00000008` | Bus Error (`BERR`) | Caught temporarily during `rb`/`rw`/`rl`, `wb`/`ww`/`wl`, `db`/`dw`/`dl`, `scan`, and `test` so unmapped bus reads display `XX` instead of halting the system. |
| **9** | `0x00000024` | Hardware Trace (`SR.T1`) | Used by the `s` (single-step) command inside the `bp>` debugger prompt to execute exactly one instruction and re-enter the debugger. |
| **26** | `0x00000068` | Level 2 Autovector (`IRQ2`) | Used by `irqtest` and `logger` for 1 Hz square-wave timing from the DS1307 RTC (`JP3 Pin 28`). |
| **44** | `0x000000B0` | `TRAP #12` (`0x4E4C`) | Used exclusively for software breakpoints (`bp`). Leaves firmware `TRAP #13` (SD/SPI), `TRAP #14` (EFP), and `TRAP #15` (`libeasy68k` console I/O) untouched. |

---

## 2. Terminal Line Editor & History (`mon_readline`)

All interactive prompts (`030>`, `asm`, and `bp>`) use a VT100-compatible bounded line editor with an 8-entry command history ring buffer:

| Key / Escape Sequence | Action |
| :--- | :--- |
| `Left` / `Right` Arrow | Move cursor one character left or right within the current line |
| `Up` / `Down` Arrow | Recall previous or next command from the 8-entry history buffer |
| `Home` / `Ctrl+A` | Move cursor to the start of the line |
| `End` / `Ctrl+E` | Move cursor to the end of the line |
| `Backspace` / `Delete` | Delete character before (`BS`/`DEL`) or at (`Delete`) the cursor |
| `Ctrl+U` | Erase the entire current line and reset cursor to column 0 |
| `Enter` (`CR`/`LF`) | Submit command (empty lines are ignored by history; duplicate consecutive commands are deduplicated) |

---

## 3. Unified Symbol Table (`symbols.h` / `symbols.c`)

`memmon` maintains a single sorted symbol table (`O(log N)` binary search by address; case-insensitive lookup by name) shared across **`dis`**, **`asm`**, **`bp`**, **`db`/`dw`/`dl`**, **`go`**, and **`sym`**:

```text
030> sym PLD1
00F00043  PLD1_SER_IO           PLD1 Serial: Bit0=SDA, Bit1=SCL, Bit2=OW_DQ
00F0004D  PLD1_BTN_RD           PLD1 Input: Bit1=Button (Active Low)
00F0004F  PLD1_OW_RD            PLD1 Input: Bit0=SDA_LATCH, Bit1=OW_DQ
```

### Symbol Groups Included
* **CPU Exception Vectors (`0x00000000`–`0x000000BC`):** `VEC_RESET_SSP` through `VEC_TRAP15_E68K` (including `VEC_TRACE` and `VEC_TRAP12`).
* **Firmware System Data Block & EFPs (`0x00000400`–`0x00000490`):** `_TIMER_100HZ`, `SDB_CPU_INFO`, `EFP_PRINT`, `EFP_SD_READ`, etc.
* **Onboard ROM & MC68681/XR68C681 DUART (`0x00E00000`–`0x00F0001F`):** `ROM_BASE`, `EMUTOS_ROM_BASE`, `DUART_SRA`, `DUART_RBA_TBA`, `DUART_OPR_SET`, `DUART_OPR_CLR`, etc.
* **Dual-PLD Expansion Board (`0x00F00043`–`0x00F00057`):** `PLD1_SER_IO`, `PLD1_BTN_RD`, `PLD1_OW_RD`, `PAR_IN_A`, `PAR_OUT_A`, `PAR_IN_B`, `PAR_OUT_B`.
* **Expansion I/O & Atari ST / EmuTOS Registers (`0x00F80000`–`0xFFFFFC06`):** `EXP_DUART_*`, `ST_VBASE*`, `ST_PSG_*`, `MFP_*`, `ACIA_*`.

---

## 4. Interactive Single-Line Assembler (`asm`)

Enter interactive assembly mode at any RAM address or symbol (default `0x00200000`):

```text
030> asm 0x200000
00200000: move.b PAR_IN_A, d0
  00200000: 1039 00F0 0051         move.b    PAR_IN_A,d0
00200006: move.b d0, PAR_OUT_A
  00200006: 13C0 00F0 0053         move.b    d0,PAR_OUT_A
0020000C: bra.s 0x200000
  0020000C: 60F2                   bra.s     $00200000
0020000E: .
```

### Assembler Features & Rules
* **Immediate Disassembly Feedback:** Every assembled instruction is immediately disassembled back to the console so you can verify opcodes, addressing modes, and branch displacements.
* **Automatic Cache Flush:** Exiting `asm` (via `.` or an empty line) flushes the 68030 Instruction and Data caches (`CACR`) so newly written opcodes execute safely.
* **Supported Addressing Modes:** Data/Address registers (`D0–D7`, `A0–A7`, `SP`), indirect `(An)`, post-increment `(An)+`, pre-decrement `-(An)`, displacement `d16(An)`, indexed `d8(An,Xn)`, immediate `#val`, absolute `.w`/`.l`, symbol names (`PAR_OUT_A`), and PC-relative branches (`BRA`, `BSR`, `Bcc`, `DBcc`).

---

## 5. Breakpoints, Single-Stepping & Register Inspection

### Setting & Managing Breakpoints (`030>`)

| Command | Action |
| :--- | :--- |
| `bp <addr\|sym>` | Save original 16-bit opcode at `<addr>` and patch `0x4E4C` (`TRAP #12`). Up to **8** simultaneous breakpoints are supported. |
| `bp` | Display all active breakpoint slots (`#0`–`#7`), addresses, and saved original opcodes. |
| `bc <addr\|sym>` | Restore original opcode and free the breakpoint slot at `<addr>`. |
| `bc` | Clear all active breakpoints and restore all original opcodes. |
| `go [addr\|sym]` | Jump to `[addr]` (default `0x00E10000`) with current registers/breakpoints active. |

### Interactive Breakpoint Prompt (`bp>`)

When target code hits a `TRAP #12` breakpoint (or finishes a hardware trace single-step), `memmon` saves all CPU registers (`D0–D7`, `A0–A7`, `USP`, `PC`, `SR`, `CACR`, `VBR`), temporarily restores the original instruction opcode at `PC`, prints the register dump plus the next disassembled instruction, and enters **`bp>`**:

| Command | Action |
| :--- | :--- |
| `s` | **Single-Step:** Sets `SR.T1` (`0x8000`) and executes **one** instruction via Vector 9 (`VEC_TRACE`), automatically re-arming any breakpoint at the stepped address afterward. |
| `c` | **Continue:** Re-arms breakpoints and resumes full-speed execution. |
| `reg` | Print all 68030 registers (`D0–D7`, `A0–A7`, `PC`, `USP`, `SR` with decoded `T1/S/I/XNZVC` flags, `CACR`, `VBR`). |
| `reg <name> <val>` | Modify a register before continuing or stepping (e.g., `reg d0 0x1234`, `reg pc 0x200004`, `reg sr 0x2000`). |
| `dis [addr] [n]` | Disassemble `n` instructions starting at `[addr]` (defaults to current `PC`). |
| `db [addr] [len]` | Hex + ASCII byte dump (defaults to current `PC`). |
| `dl [addr] [len]` | 32-bit longword dump. |
| `q` | Abort target execution cleanly and return to the main `030>` monitor prompt. |

### Example Debugging Walkthrough

```text
030> bp 0x200006
Breakpoint #0 set at 0x00200006 (orig=0x13C0)
030> go 0x200000

*** BREAKPOINT hit at PC=00200006 ***
  D0: 00000055  D1: 00000000  D2: 00000000  D3: 00000000
  D4: 00000000  D5: 00000000  D6: 00000000  D7: 00000000
  A0: 00000000  A1: 00000000  A2: 00000000  A3: 00000000
  A4: 00000000  A5: 00000000  A6: 00000000  A7: 0007FFFC
  PC: 00200006  USP: 0007F000  SR: 2000 [..S.0.....]
  CACR: 00000000  VBR: 00000000
  => 00200006: 13C0 00F0 0053         move.b    d0,PAR_OUT_A
bp> reg d0 0xAA
bp> s
  => 0020000C: 60F2                   bra.s     $00200000
bp> q
```

---

## 6. Memory Inspection, Bus Diagnostics & SD Card I/O

### Safe Memory & Bus Commands

| Command | Description |
| :--- | :--- |
| `rb` / `rw` / `rl <addr>` | Bus-error-safe byte / word / longword read |
| `wb` / `ww` / `wl <addr> <val>` | Bus-error-safe byte / word / longword write |
| `db` / `dw` / `dl <addr> [count]` | Formatted hex + ASCII dump (`XX` indicates `BERR` / unmapped address) |
| `fill <start> <end> <val>` | Fill memory range with byte value |
| `test <start> <end>` | Destructive RAM diagnostic (walking ones/zeros + address-in-address pattern) |
| `scan [step]` | Probe address space (`0x00000000`–`0x00FFFFFF`) for bus-error boundaries |
| `lb` / `lw` / `ll <addr>` | Tight read loop for oscilloscope probing (press any key to stop) |
| `sb` / `sw` / `sl <addr> <val>` | Tight write loop for oscilloscope probing (press any key to stop) |
| `bits <addr>` | Interactive bit-level toggle tool for hardware registers (`0`–`7` toggles bits live) |
| `c` / `f` | Toggle or flush 68030 Instruction & Data caches (`CACR`) |

### FAT32 SD Card Binary Transfer

| Command | Description |
| :--- | :--- |
| `load <file> [addr]` | Load a binary file from the SD card into RAM (default `0x00028000`) |
| `save <file> <start> <end\|+len>` | Write a RAM region (`start..end` inclusive, or `+byte_count`) to the SD card |

```text
030> save routine.bin 0x200000 +0x10
Saved 16 bytes (0x00200000..0x0020000F) to routine.bin
```

---

## 7. Expansion Board & Multi-Bus Hardware Commands

`memmon` includes built-in drivers (`rosco_hw/`) with automatic clock calibration (`rdelay_calibrate()` supporting both **8 MHz** and **16 MHz** oscillators) and shared 24C32 EEPROM logging (`rosco_log.h`):

| Command | Hardware Tested | Description |
| :--- | :--- | :--- |
| `i2cscan` | PLD #1 I2C Bus (`0x00F00043`) | Scans 7-bit I2C addresses (`0x68` DS1307 RTC, `0x50` 24C32 EEPROM) |
| `rtc [YY MM DD WD HH MM SS]` | DS1307 RTC (`0x68`) | Read current date/time or set RTC registers |
| `ee24 <addr> [val]` | 24C32 EEPROM (`0x50`) | Read or write individual bytes in the 4 KB EEPROM |
| `owid` | DS18B20 1-Wire (`Pin 23`) | Read and CRC-verify the 64-bit DS18B20 laser-etched ROM ID |
| `temp` | DS18B20 1-Wire (`Pin 23`) | Trigger temperature conversion and print reading in `°C` |
| `partest` | 74HCT541 / 74HCT574 (`0x00F00051`–`0x57`) | Mirror Port A/B switches to LEDs live |
| `irqtest` | DS1307 SQW → `IRQ2` (`JP3 Pin 28`) | Enable 1 Hz square wave and count Level 2 interrupts |
| `logger` | All 4 Expansion Buses | Full interactive data logger sharing the `rosco_log` EEPROM format (`0x0000` header + 408 × 10-byte slots) with standalone `exptest` |


## Boot Configuration, Display Modes & Serial Transfers

### Persistent Boot Defaults (`bootcfg`)
Inspect or update the DS1307 battery-backed NVRAM (`0x08`–`0x1F`) used by `kemojo_ikbd` at power-up:
* `bootcfg` — Show current saved video mode, boot target, custom filename, and auto-remember flag.
* `bootcfg mode <0-4>` — Set default Xosera display mode (`0`=Serial only, `1`=80×30, `2`=106×30, `3`=80×60, `4`=106×60).
* `bootcfg boot <S|M|C>` — Set default boot program (`S`=`/SHELL.BIN`, `M`=`/MEMMON.BIN`, `C`=Custom file).
* `bootcfg file </NAME.BIN>` — Set custom binary path and switch boot target to `C`.
* `bootcfg auto <0|1>` — Toggle whether interactive selections during the 2-second boot menu overwrite saved defaults.
* `bootcfg reset` — Restore factory defaults (`mode 2`, `boot S`, `auto 1`, `/EXPTEST.BIN`).

### Live Xosera Mode Switching (`mode [1-4]`)
* `mode` — Opens interactive display mode selector (`1`–`4`).
* `mode 1` / `2` / `3` / `4` — Switches immediately between `640×480` / `848×480` and `8×16` (30-row) / `8×8` (60-row) text modes while syncing firmware `xosera_ansiterm` dimensions.

### E-Kermit Binary Transfers & Execution (`rx`, `rxs`, `go`)
* `rx [addr]` — Receive binary via E-Kermit 1.6 into RAM (default `0x00080000`) and update the default `go` address.
* `rxs [addr]` — Receive binary via E-Kermit 1.6 into RAM and automatically save to the FAT32 SD card using the transmitted filename.
* `go [addr]` — Execute code at `addr` (defaults to the last `load`/`rx`/`rxs` address, or `0x00028000`) with odd-address and bus-error checks.
* Host transfer helper (`tools/send_serial_cmd.py`): Opens `/dev/cu.usbserial-*` at `115200` baud on a single descriptor with `5 ms` character pacing before launching `kermit -i -s <file>.bin`.
