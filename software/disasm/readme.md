# 68030 Disassembler for rosco_m68k Classic v2

Port of **Markus Fritze's 68k Disassembler** (`68kDisassembler.c`, GPLv2+) to the **rosco_m68k Classic v2** (MC68030, no FPU) using `easy68k` and `kmain()`.

---

## Summary of Changes

### 1. Platform & Library Integration
- **Headers:** Replaced Hatari/Atari ST headers (`config.h`, `sysdeps.h`, `newcpu.h`, `tos.h`) with standard freestanding C headers (`<stdint.h>`, `<stdbool.h>`, `<ctype.h>`, `<string.h>`, `<stdlib.h>`, `<stdio.h>`) and `<easy68k/easy68k.h>`.
- **Direct Memory Reads:** Replaced Hatari's `get_word(addr)` with a direct big-endian 16-bit memory dereference (`*(volatile unsigned short *)(addr & ~1L)`).
- **Console I/O & Entry Point:** Replaced `FILE *` output (`fprintf`) in `m68k_disasm()` with `e68Println()`, and added an interactive `kmain()` loop using `e68Print()` and `e68ReadlnStr()` to step through instructions, jump to hex addresses, or quit.

### 2. CPU Configuration & Compiler Compatibility
- **Target CPU Mask:** Configured `optionCPUTypeMask` for `MC68000 | MC68010 | MC68020 | MC68030` (excluding `MC_FPU` so F-line opcodes without a 68881/68882 FPU decode cleanly as `DC.W`).
- **Signed `char` Fix (`-fsigned-char`):** `m68k-elf-rosco-gcc` defaults to unsigned `char`, which caused `-1` custom size markers in `OpcodeTable` (`{-1, ...}`) to evaluate as `255`. Adding `-fsigned-char` restored size decoding.
- **Optimization & Aliasing (`-O1`):** Reduced optimization from `-O2` to `-O1` and ensured `const OpcodeTableStruct *ots` consistency to prevent GCC from mis-optimizing register reuse across the `goto more;` opcode-matching back-edge.
- **Safety & Warning Fixes (`-Wall -Wextra -Werror`):**
  - Added a `NULL` check in `Disass68kSpecialRegister()` before calling `strcpy()` when lowercase register output is enabled.
  - Moved `char buf` outside the inner `if` scope in `Disass68k()` to eliminate a dangling pointer during condition-code formatting.
  - Added explicit braces around the nested `if/else` in `Disass68kEA()` (`bdSize == 1` full extension format).

### 3. Symbol Table & Auto-Data Rendering
- **Built-in Symbols (`USE_SYMBOLS = 1`):** Replaced external file-based symbol loading (`DisassSymbols.txt`) with an in-memory lookup table covering:
  - **680x0 CPU Exception Vectors** (`$00000000–$000000BF`, e.g., `VEC_RESET_SSP`, `VEC_RESET_PC`, `VEC_BUS_ERROR`, `VEC_TRAP15_E68K`)
  - **rosco_m68k System Data Block (SDB)** (`$00000400–$00000420`, e.g., `SDB_MAGIC`, `SDB_MEMSIZE`, `SDB_UART_BASE`)
  - **Extension Function Pointers (EFP)** (`$00000440–$00000490`, e.g., `EFP_PRINT`, `EFP_PROGLOAD`, `EFP_PROG_EXIT`)
  - **XR68C681 DUART Registers** (`$00F00001–$00F0001F`) and base memory regions (`ROM_BASE`, `IO_BASE`, `EXP_IO_BASE`).
- **Label & Column Layout:** Enabled the label column (`optionPosLabel = 31`) and adjusted column offsets so multi-word hex dumps, symbol labels, opcodes, and operands align without truncation.
- **Automatic Vector/SDB Data Rendering:** Addresses below `$000004C0` automatically render as 32-bit `dc.l` longwords (with `-> SYMBOL` target annotations) instead of instructions.

### 4. Build System (`Makefile`)
- Integrated with `$(ROSCO_M68K_DIR)/code/software/software.mk` targeting `CPU=68030`.
- Linked against `-leasy68k -lprintf` with `EXTRA_CFLAGS` configured for `-O1 -fsigned-char` and legacy table initializer warnings suppressed.
- Added `upload`, `sd-upload`, and `term` targets using `kermit` at `115200` baud.
