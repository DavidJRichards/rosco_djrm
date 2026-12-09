# `memmon` 68000/68030 Interactive Assembler & Debugger Guide

Reference guide for the integrated single-line assembler, `TRAP #12` software breakpoints, 68030 hardware Trace single-stepping, register editor, and `rosco_m68k` hardware/firmware symbol resolver.

---

## 1. Command Summary

| Command | Arguments | Description |
| :--- | :--- | :--- |
| **`asm`** | `[addr]` | Interactive line-by-line 68000/68030 assembler (blank line or `.` exits) |
| **`dis`** | `[addr] [lines]` | Bus-error-safe 68000/68030 disassembler (defaults to cursor, 16 lines) |
| **`bp`** | `[addr]` | Set a `TRAP #12` software breakpoint at an even RAM address, or list active breakpoints |
| **`bc`** | `[addr]` | Clear one breakpoint at `addr`, or clear all active breakpoints |
| **`reg`** | `[reg] [val]` | Display all 68030 registers (`D0–D7`, `A0–A7`, `USP`, `PC`, `SR`, `CACR`, `VBR`) or modify one |
| **`sym`** | `[filter]` | Display built-in `rosco_m68k` firmware & expansion board symbols (optionally filtered) |
| **`go`** | `[addr]` | Flush 68030 I/D caches and execute subroutine at `addr` (default `0x00E10000`) |

---

## 2. Number Formats & Built-In `rosco_m68k` Symbols (`sym`)

Every address and operand parser across `memmon` (`asm`, `dis`, `bp`, `bc`, `go`, `load`, `db`/`dw`/`dl`, `rb`/`rw`/`rl`, `wb`/`ww`/`wl`) accepts hexadecimal numbers, decimal prefixes, and built-in `rosco_m68k` symbol names interchangeably:

* **Hexadecimal (Default):** `200000`, `0x200000`, or `$F00053`
* **Decimal:** `#512` or `0d250`
* **Symbol Names:** Resolved directly against the built-in symbol table (`sym [filter]`):

| Symbol | Address | Description |
| :--- | :--- | :--- |
| `_SYS_VECTORS` | `0x00000000` | 68030 Exception Vector Table (1 KB) |
| `_TIMER_100HZ` | `0x0000040C` | Firmware 100 Hz system tick counter (32-bit) |
| `_CPU_INFO` | `0x00000414` | Firmware CPU type & speed info |
| `_EFP_TABLE` | `0x00000420` | Extension Function Pointer table |
| `_LOAD_ADDRESS` | `0x00028000` | Standard `roscode1.bin` RAM load address |
| `_ROM_BASE` | `0x00E00000` | Onboard firmware Flash ROM base |
| `_EMUTOS_BASE` | `0x00E10000` | EmuTOS ROM entry / image base |
| `DUART_BASE` | `0x00F00001` | MC68681 / XR68C681 DUART base |
| `DUART_SRA` | `0x00F00003` | DUART Channel A Status Register |
| `DUART_TBA` / `RBA` | `0x00F00007` | DUART Channel A Tx / Rx Holding Register |
| `DUART_ISR` / `IMR` | `0x00F0000B` | DUART Interrupt Status / Mask Register |
| `DUART_IVR` | `0x00F00019` | DUART Interrupt Vector Register |
| `DUART_OPR_SET` | `0x00F0001D` | DUART Output Port Bit Set (`0x08` = onboard Red LED) |
| `DUART_OPR_CLR` | `0x00F0001F` | DUART Output Port Bit Clear |
| `PLD1_SER_IO` | `0x00F00043` | PLD #1 Serial I/O (`Bit 0=SDA`, `Bit 1=SCL`, `Bit 2=OW_DQ`) |
| `PLD1_BTN_RD` | `0x00F0004D` | PLD #1 Push-Button Input (`Bit 1`, active-low) |
| `PLD1_OW_RD` | `0x00F0004F` | PLD #1 1-Wire Readback (`Bit 0=SDA_LATCH`, `Bit 1=OW_DQ`) |
| `PAR_IN_A` | `0x00F00051` | PLD #2 Port A Input (`74HCT541 #1` 8-bit switches) |
| `PAR_OUT_A` | `0x00F00053` | PLD #2 Port A Output (`74HCT574 #1` 8-bit LEDs) |
| `PAR_IN_B` | `0x00F00055` | PLD #2 Port B Input (`74HCT541 #2`) |
| `PAR_OUT_B` | `0x00F00057` | PLD #2 Port B Output (`74HCT574 #2`) |

---

## 3. Single-Line 68000/68030 Assembler (`asm`)

Enter `asm [addr]` to assemble instructions directly into RAM. Each line is verified via read-back (`safe_write16` / `safe_read16`) and the 68030 instruction and data caches are flushed automatically upon exit (enter a blank line or `.` to return to `030>`).

### Supported Mnemonics & Addressing Modes
* **Addressing Modes:** `Dn`, `An` (`SP`), `(An)`, `(An)+`, `-(An)`, `$abs.L` / symbols, and `#imm`
* **Control & Traps:** `NOP`, `RTS`, `RTE`, `RTR`, `RESET`, `ILLEGAL`, `TRAP #0..15` (accepts decimal `0..15` or hex `0x0..0xF`)
* **Data Movement:** `MOVE.B/.W/.L`, `MOVEA.W/.L`, `MOVEQ #imm8, Dn`, `LEA <abs|sym>, An`, `CLR.B/.W/.L`
* **Arithmetic & Logic:** `ADD`, `SUB`, `CMP`, `AND`, `OR`, `ADDQ #1..8`, `SUBQ #1..8`, `TST.B/.W/.L`
* **Branches & Jumps:** `BRA`, `BSR`, `BEQ`, `BNE`, `BCS`/`BLO`, `BCC`/`BHS`, `BMI`, `BPL`, `BLT`, `BGE`, `BLE`, `BGT`, `BHI`, `BLS`, `BVC`, `BVS` (auto-selects 8-bit or 16-bit PC-relative displacement), `DBRA`/`DBF Dn, target`, `JMP`, `JSR`
* **Data Directives:** `DC.W <val>`, `DC.L <val>`

---

## 4. Breakpoints, Single-Stepping & Register Inspection (`bp`, `reg`, `bp>`)

### Software Breakpoints (`bp` / `bc`)
* `bp <addr>` saves the original 16-bit instruction at `<addr>` (up to 8 active slots) and patches `0x4E4E` (`TRAP #12`, Vector 44 at `0x000000B8`).
* When execution reaches the breakpoint—or encounters an inline `TRAP #12` instruction—the exception handler saves `D0–D7`, `A0–A7`, `USP`, `SR`, `PC`, `CACR`, and `VBR`, automatically restores the patched opcode, disassembles the next instruction, and opens the interactive **`bp>`** debug prompt.

### Interactive `bp>` Prompt Commands

| Command | Action |
| :--- | :--- |
| **`c`** / **`cont`** | Clear Trace bit (`T=0`) and resume execution from `g_regs.pc` |
| **`s`** / **`step`** | Set 68030 hardware Trace bit (`SR \|= 0x8000`, Vector 9) to execute one instruction and pause again |
| **`reg [r] [val]`** | View registers or update `d0–d7`, `a0–a7`, `sp`, `usp`, `pc`, `sr`, `cacr`, or `vbr` before continuing |
| **`dis [addr] [n]`** | Disassemble instructions (defaults to current `PC`) |
| **`db [addr] [len]`** | Dump memory bytes around the breakpoint |
| **`bp [addr]`** / **`bc [addr]`** | Set or clear breakpoints while paused |
| **`sym [filter]`** | Look up `rosco_m68k` symbols while paused |
| **`q`** / **`abort`** | Abort the paused routine and return cleanly to the `030>` prompt |

---

## 5. Complete Hands-On Walkthrough

```text
030> sym PAR
--- rosco_m68k Hardware & Firmware Symbols ---
  0x00F00051  PAR_IN_A        PLD2 Port A In  (74HCT541 #1 Switches)
  0x00F00053  PAR_OUT_A       PLD2 Port A Out (74HCT574 #1 LEDs)
  0x00F00055  PAR_IN_B        PLD2 Port B In  (74HCT541 #2)
  0x00F00057  PAR_OUT_B       PLD2 Port B Out (74HCT574 #2)

030> asm 0x200000
Interactive 68000/68030 Assembler (blank line or '.' to exit):
0x00200000 > move.b #0x55, PAR_OUT_A
  13FC 0055 00F0 0053
0x00200008 > moveq #0x42, d0
  7042
0x0020000A > trap #12
  4E4E
0x0020000C > rts
  4E75
0x0020000E > .

030> bp 0x200008
Breakpoint #0 set at 0x00200008 (saved 0x7042)

030> go 0x200000
Executing at 0x00200000...

*** BREAKPOINT HIT at 0x00200008 ***
  D0: 00000000  D4: AD5E9D07  A0: 00200000  A4: 0000A258
  ...
  PC: 00200008  USP: DEB60D41  SR: 2000 [T=0 S=1 I=0 -----]
\$00200008:7042                                moveq     #\$42,d0
Paused. Commands: c(ont) | s(tep) | reg | dis | db/dl | bp/bc | q(uit)
bp> s
*** STEP at 0x0020000A ***
  D0: 00000042  ...
  PC: 0020000A  USP: DEB60D41  SR: A004 [T=1 S=1 I=0 --Z--]
\$0020000A:4e4e                                trap      #\$e
bp> reg d0 0x99
Updated d0 = 0x00000099
bp> c
Returned to monitor.
030>
```