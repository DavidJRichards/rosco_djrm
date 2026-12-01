# Decoded Constants & Register Identifiers

Reference of built-in numeric, ASCII, FPU, and control register constants decoded by the 68030 disassembler.

---

## 1. 32-Bit Four-Character Constants (Cookies)

In `Disass68kNumber()`, any 32-bit immediate or displacement value where all 4 bytes are alphanumeric (`A–Z`, `a–z`, `0–9`) or underscore (`_`) is automatically decoded as a 4-character ASCII literal (commonly used for Atari/EmuTOS cookie jar tags):

| Raw Hex Value | Decoded Output | Description |
| :--- | :--- | :--- |
| `$5F435055` | `'_CPU'` | Processor type cookie |
| `$5F465055` | `'_FPU'` | Floating-point unit cookie |
| `$5F56444F` | `'_VDO'` | Video hardware cookie |
| `$5F4D4348` | `'_MCH'` | Machine type cookie |
| `$5F534E44` | `'_SND'` | Sound hardware cookie |
| `$45544F53` | `'ETOS'` | EmuTOS signature |

*Values outside `-9..9` that do not form 4 printable cookie characters are formatted in lowercase hex (`$xx`).*

---

## 2. FPU ROM Constants (`FMOVECR #const,FPn`)

When decoding `FMOVECR`, the 7-bit ROM offset (`0x00–0x3F`) is annotated in the comment column with its mathematical constant:

| Hex Offset | Constant / Annotation | Approximate Value |
| :--- | :--- | :--- |
| `$00` | `PI` | $\pi \approx 3.14159265$ |
| `$0B` | `Log10(2)` | $\log_{10}(2) \approx 0.30102999$ |
| `$0C` | `e` | $e \approx 2.71828182$ |
| `$0D` | `Log2(e)` | $\log_2(e) \approx 1.44269504$ |
| `$0E` | `Log10(e)` | $\log_{10}(e) \approx 0.43429448$ |
| `$0F` | `0.0` | $0.0$ |
| `$30` | `ln(2)` | $\ln(2) \approx 0.69314718$ |
| `$31` | `ln(10)` | $\ln(10) \approx 2.30258509$ |
| `$32` | `10^0` (`100` in source) | $10^0 = 1$ |
| `$33` | `10^1` | $10^1$ |
| `$34` | `10^2` | $10^2$ |
| `$35` | `10^4` | $10^4$ |
| `$36` | `10^8` | $10^8$ |
| `$37` | `10^16` | $10^{16}$ |
| `$38` | `10^32` | $10^{32}$ |
| `$39` | `10^64` | $10^{64}$ |
| `$3A` | `10^128` | $10^{128}$ |
| `$3B` | `10^256` | $10^{256}$ |
| `$3C` | `10^512` | $10^{512}$ |
| `$3D` | `10^1024` | $10^{1024}$ |
| `$3E` | `10^2048` | $10^{2048}$ |
| `$3F` | `10^4096` | $10^{4096}$ |

---

## 3. Control, MMU & Cache Register Codes (`MOVEC` / `PMOVE` / `CINV` / `CPUSH`)

### `MOVEC` Control Registers

| Encoding | Register | Processor | Description |
| :--- | :--- | :--- | :--- |
| `$000` | `sfc` | 68010+ | Source Function Code |
| `$001` | `dfc` | 68010+ | Destination Function Code |
| `$002` | `cacr` | 68020+ | Cache Control Register |
| `$003` | `tc` | 68040+ | MMU Translation Control |
| `$004` / `$005` | `itt0` / `itt1` | 68040+ | Instruction Transparent Translation 0/1 |
| `$006` / `$007` | `dtt0` / `dtt1` | 68040+ | Data Transparent Translation 0/1 |
| `$008` | `buscr` | 68060 | Bus Control Register |
| `$800` | `usp` | 68010+ | User Stack Pointer |
| `$801` | `vbr` | 68010+ | Vector Base Register |
| `$802` | `caar` | 68020/030 | Cache Address Register |
| `$803` | `msp` | 68020–040 | Master Stack Pointer |
| `$804` | `isp` | 68020–040 | Interrupt Stack Pointer |
| `$805` | `mmusr` | 68040 | MMU Status Register |
| `$806` / `$807` | `urp` / `srp` | 68040+ | User / Supervisor Root Pointer |
| `$808` | `pcr` | 68060 | Processor Configuration Register |

### 68030 / 68851 PMMU Registers (`PMOVE`)

| Register | Description |
| :--- | :--- |
| `tc` | Translation Control Register |
| `srp` / `crp` / `drp` | Supervisor / CPU / DMA Root Pointer |
| `tt0` / `tt1` | Transparent Translation Registers 0 & 1 (68030) |
| `mmusr` | MMU Status Register |
| `cal` / `val` / `sccr` / `acr` | 68851 Access / Stack / Status Registers |

### Cache Identifiers (`CINVL` / `CINVP` / `CINVA` / `CPUSH*`)

| Mnemonic | Cache Target |
| :--- | :--- |
| `nc` | No cache selected |
| `ic` | Instruction Cache |
| `dc` | Data Cache |
| `ic/dc` | Both Instruction & Data Caches |

---

## 4. Atari ST Line-A Opcode Comments (`$A000–$A00F`)

When decoding `$Axxx` Line-A traps, values `$A000` through `$A00F` append the corresponding graphics routine name as a comment:

| Opcode | Comment | Opcode | Comment |
| :--- | :--- | :--- | :--- |
| `$A000` | `Line-A Initialization` | `$A008` | `Text block transfer` |
| `$A001` | `Put pixel` | `$A009` | `Show mouse` |
| `$A002` | `Get pixel` | `$A00A` | `Hide mouse` |
| `$A003` | `Arbitrary line` | `$A00B` | `Transform mouse` |
| `$A004` | `Horizontal line` | `$A00C` | `Undraw sprite` |
| `$A005` | `Filled rectangle` | `$A00D` | `Draw sprite` |
| `$A006` | `Filled polygon` | `$A00E` | `Copy raster form` |
| `$A007` | `Bit block transfer` | `$A00F` | `Seedfill` |
