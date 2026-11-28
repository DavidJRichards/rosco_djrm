# MC68030 MMU Register & Descriptor Bit-Field Cheat Sheet

Quick-reference guide for programming the Motorola **MC68030** Memory Management Unit in C and GNU `m68k-elf` assembly.

---

## 1. GNU `gas` Inline Assembly Quick Reference

GNU `m68k-elf` assembler uses **unsized** `pmove` mnemonics and refers to `MMUSR` as **`%psr`**:

| Operation | GNU `gas` Syntax | Notes |
| :--- | :--- | :--- |
| **Read/Write `TC`** | `pmove %tc, mem` / `pmove mem, %tc` | 32-bit memory operand (`uint32_t`). |
| **Read/Write `CRP`** | `pmove %crp, mem` / `pmove mem, %crp` | 64-bit memory operand (`uint64_t`). |
| **Read/Write `SRP`** | `pmove %srp, mem` / `pmove mem, %srp` | 64-bit memory operand (`uint64_t`). |
| **Read/Write `TT0`/`TT1`** | `pmove %tt0, mem` / `pmove mem, %tt0` | 32-bit memory operand (`uint32_t`). |
| **Read `MMUSR`** | `pmove %psr, mem` | 16-bit memory operand (`uint16_t`). |
| **Flush ATC (TLB)** | `pflusha` | Must run after modifying any page table in RAM. |
| **Probe Read/Write** | `ptestr %dfc, (%a0), #7` / `ptestw %dfc, (%a0), #7` | Uses `DFC` for Function Code; updates `%psr`. |

---

## 2. Translation Control Register (`TC` — 32-bit)

Controls master enable, root pointer selection, page size, and address bit slicing.

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`31`** | **`E`** | **Enable**: `1` = Address translation active, `0` = Disabled. |
| **`30:26`** | `—` | Reserved (must be `0`). |
| **`25`** | **`SRE`** | **Supervisor Root Enable**: `1` = Supervisor uses `SRP` & User uses `CRP`; `0` = Both use `CRP`. |
| **`24`** | **`FCL`** | **Function Code Lookup**: `1` = Top table indexed by FC (`0`–`7`); `0` = Disabled. |
| **`23:20`** | **`PS`** | **Page Size**: `2^PS` bytes (`8` = 256 B, `10` = 1 KB, `12` = 4 KB, `13` = 8 KB, `15` = 32 KB). |
| **`19:16`** | **`IS`** | **Initial Shift**: Number of top address bits (`A31` downward) ignored (`0`–`15`). `8` = 24-bit space. |
| **`15:12`** | **`TIA`** | **Table Index A**: Bit width of Level 1 table index (`0`–`15`). |
| **`11:8`** | **`TIB`** | **Table Index B**: Bit width of Level 2 table index (`0` = skip level). |
| **`7:4`** | **`TIC`** | **Table Index C**: Bit width of Level 3 table index (`0` = skip level). |
| **`3:0`** | **`TID`** | **Table Index D**: Bit width of Level 4 table index (`0` = skip level). |

> **Geometry Rule:** `IS + TIA + TIB + TIC + TID + PS` must equal **`32`** (unless an early page descriptor terminates the walk).

---

## 3. Root Pointers (`CRP` & `SRP` — 64-bit)

Both `CRP` and `SRP` are 64-bit registers split into an upper 32-bit control word and a lower 32-bit table base address.

### Upper 32 Bits (`Bits 63:32`)

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`63`** | **`L/U`** | **Lower/Upper Limit**: `0` = Upper limit (index must be `<= Limit`), `1` = Lower limit (`>= Limit`). |
| **`62:48`** | **`Limit`** | Table index bounds check (`0x7FFF` with `L/U = 0` disables bounds checking). |
| **`47:34`** | `—` | Reserved (write as `0`). |
| **`33:32`** | **`DT`** | **Descriptor Type**: `00` = Invalid, `01` = Page Descriptor, `10` = Valid 4-byte Table, `11` = Valid 8-byte Table. |

### Lower 32 Bits (`Bits 31:0`)

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`31:4`** | **`Table Addr`** | Physical base address of the root table (**must be 16-byte aligned**). |
| **`3:0`** | `—` | Unused (ignored by hardware, keep `0`). |

---

## 4. Transparent Translation Registers (`TT0` & `TT1` — 32-bit)

Define up to two direct-mapped, unpaged memory windows (active even when `TC` bit `31` is `0`).

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`31:24`** | **`Base`** | Logical Address Base (`A31:A24`) to match. |
| **`23:16`** | **`Mask`** | Logical Address Mask (`1` = ignore bit / "don't care", `0` = must match `Base`). |
| **`15`** | **`E`** | **Enable**: `1` = Active, `0` = Disabled. |
| **`14:11`** | `—` | Reserved (must be `0`). |
| **`10`** | **`CI`** | **Cache Inhibit**: `1` = Bypass 68030 I/D caches (essential for I/O), `0` = Allow caching. |
| **`9`** | **`R/W`** | **Read/Write Match**: `1` = Match Reads only, `0` = Match Writes only (ignored if `RWM = 1`). |
| **`8`** | **`RWM`** | **Read/Write Mask**: `1` = Match **both** Reads and Writes, `0` = Use bit `9`. |
| **`7`** | `—` | Reserved (`0`). |
| **`6:4`** | **`FC Base`** | Function Code (`0`–`7`) to match. |
| **`3`** | `—` | Reserved (`0`). |
| **`2:0`** | **`FC Mask`** | Function Code Mask (`1` = ignore FC bit; `111` = match all FCs except CPU space `7`). |

---

## 5. Short-Format Descriptors (4-Byte — `DT = 2` in Parent)

Used in 4-byte translation tables (must be 16-byte aligned at table start).

### Short Table Descriptor (Points to Next-Level Table)

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`31:4`** | **`Table Addr`** | 16-byte aligned physical base address of child table. |
| **`3`** | **`U`** | **Used**: Set to `1` automatically by MMU hardware when traversed. |
| **`2`** | **`WP`** | **Write Protect**: `1` = Force Read-Only for all child entries beneath this table. |
| **`1:0`** | **`DT`** | **Descriptor Type**: `10` (`2`) = Valid 4-byte Table Descriptor (`00` = Invalid). |

### Short Page Descriptor (Terminates Walk at Physical Page)

| Bits | Name | Description |
| :--- | :--- | :--- |
| **`31:PS`** | **`Page Addr`** | Physical base address of the page (aligned to `2^PS` bytes). |
| **`6`** | **`CI`** | **Cache Inhibit**: `1` = Disable 68030 data/instruction caches for this page. |
| **`5`** | `—` | Reserved (`0`). |
| **`4`** | **`M`** | **Modified**: Set to `1` by MMU hardware on the first write to this page ("dirty bit"). |
| **`3`** | **`U`** | **Used**: Set to `1` by MMU hardware on any read or write ("accessed bit"). |
| **`2`** | **`WP`** | **Write Protect**: `1` = Read-Only (writes trigger Vector 2 Bus Error). |
| **`1:0`** | **`DT`** | **Descriptor Type**: `01` (`1`) = Valid Page Descriptor (`00` = Invalid / unmapped). |

---

## 6. MMU Status Register (`MMUSR` / `%psr` — 16-bit)

Updated by `PTEST` (`ptestr` / `ptestw`) to report translation results and fault causes.

| Bit | Name | Meaning When `1` |
| :--- | :--- | :--- |
| **`15`** | **`B`** | **Bus Error**: Hardware bus error occurred while reading a descriptor from RAM. |
| **`14`** | **`L`** | **Limit Violation**: Table index exceeded the `Limit` set in `CRP`/`SRP` or a long descriptor. |
| **`13`** | **`S`** | **Supervisor Only**: User-mode access (`FC < 4`) attempted on a Supervisor-only descriptor. |
| **`12`** | `—` | Reserved (`0`). |
| **`11`** | **`W`** | **Write Protected**: Write access attempted on a descriptor with `WP = 1`. |
| **`10`** | **`I`** | **Invalid**: Translation terminated on an Invalid descriptor (`DT = 0`). |
| **`9`** | **`M`** | **Modified**: Target page descriptor has `M = 1` (page has been written to). |
| **`8:7`** | `—` | Reserved (`0`). |
| **`6`** | **`T`** | **Transparent**: Address matched `TT0` or `TT1` (bypassed page tables). |
| **`5:3`** | `—` | Reserved (`0`). |
| **`2:0`** | **`N`** | **Number of Levels**: Depth of page-table walk (`0`–`7`) before termination. |

---

## 7. Bus Error Stack Frame (Vector 2 — Format `$A` / `$B`)

When an MMU fault occurs, the 68030 pushes an exception frame onto the Supervisor stack (`%sp`):

| Stack Offset | Size | Field | Notes |
| :--- | :--- | :--- | :--- |
| **`+0x00`** | 16-bit | **Status Register (`SR`)** | CPU state prior to exception. |
| **`+0x02`** | 32-bit | **Program Counter (`PC`)** | Address of faulting or next instruction. |
| **`+0x06`** | 16-bit | **Format / Vector** | Top nibble `$A` (short frame) or `$B` (long frame); vector offset `0x008`. |
| **`+0x0A`** | 16-bit | **Special Status Word (`SSW`)** | Bit `8` (`DF`) = Data Fault; Bit `6` (`R/W`): `1`=Read, `0`=Write; Bits `2:0` = `FC`. |
| **`+0x10`** | 32-bit | **Data Cycle Fault Address** | Exact 32-bit logical address that triggered the MMU fault. |

* **To skip the faulting write on `RTE`**: Clear bit 8 (`DF`) of the stacked `SSW` (`bclr #8, (0x0A,%sp)`).
* **To retry the faulting access on `RTE` (Demand Paging)**: Fix the page table entry, run `pflusha`, and leave `DF = 1` untouched.

---

## 8. Common Function Codes (`FC2:FC0`)

Used in `DFC`/`SFC` for `PTEST`, `TT0`/`TT1` matching, and `SSW` fault inspection:

| Value | Binary | Address Space |
| :--- | :--- | :--- |
| **`1`** | `001` | **User Data** |
| **`2`** | `010` | **User Program** (instruction fetches) |
| **`5`** | `101` | **Supervisor Data** |
| **`6`** | `110` | **Supervisor Program** (instruction fetches) |
| **`7`** | `111` | **CPU Space** (interrupt acknowledge, coprocessor cycles) |
