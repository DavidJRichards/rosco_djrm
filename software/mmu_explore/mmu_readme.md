# MC68030 MMU Interactive Explorer for `rosco_m68k`

An interactive bare-metal C utility for exploring, testing, and learning the Motorola **MC68030** Memory Management Unit (MMU) on a **rosco_m68k** single-board computer.

---

## 1. Overview & Purpose

On power-up, the `rosco_m68k` firmware boots with the 68030 MMU disabled, leaving a clean slate for direct hardware experimentation. This utility provides a serial console menu that safely detects whether the installed CPU is a full **MC68030** (with an active MMU) or an **MC68EC030** (without an MMU), inspects internal MMU control registers, probes address translations in hardware, and demonstrates core virtual-memory concepts.

---

## 2. Project Architecture

The codebase is split into modular C files compiled with `m68k-elf-rosco-gcc` (`-mcpu=68030`):

| File(s) | Responsibility |
| :--- | :--- |
| **`mmu_explore.c`** | Entry point (`kmain`), F-line (`68EC030`) trap handler, serial line I/O, and the interactive menu loop. |
| **`mmu_hw.h` / `mmu_hw.c`** | Low-level inline assembly wrappers (`PMOVE`, `PTEST`, `PFLUSHA`) and human-readable decoders for `TC`, `CRP`, `SRP`, `TT0`, `TT1`, and `MMUSR` (`%psr`). |
| **`mmu_exp_basic.h` / `mmu_exp_basic.c`** | Builds the 512-entry 1:1 identity page table, installs the custom Vector 2 Bus Error handler, and runs **Experiments A & B**. |
| **`mmu_exp_advanced.h` / `mmu_exp_advanced.c`** | Implements User-mode transition helpers (`TRAP #0`), demand-paging fault recovery, and **Experiments C, D, & E**. |
| **`mmu_exp_tasks.h` / `mmu_exp_tasks.c`** | Implements a virtual-memory task context switcher (**Experiment F**) using separate `CRP` page tables. |

---

## 3. Core Menu Controls (`1`–`8`, `0`)

* **`(1)` Dump MMU Registers**: Reads and decodes `TC` (Translation Control), `CRP` (CPU Root Pointer), `SRP` (Supervisor Root Pointer), and `TT0`/`TT1` (Transparent Translation Registers).
* **`(2)` Standard Region `PTEST` Probes**: Runs the 68030 hardware `PTEST` instruction across key `rosco_m68k` memory regions (`0x00000000` Low RAM, `0x00080000` User RAM, `0x00E00000` ROM, `0x00F00000` I/O, and `0x01000000` 24-bit wrap-around) and decodes the resulting `MMUSR` status flags.
* **`(3)` Custom Address `PTEST` Probe**: Prompts for any 32-bit hexadecimal address and tests both Read and Write permissions in Supervisor mode.
* **`(4)` Enable `TT0` (`0x00008507`)**: Configures Transparent Translation Register 0 to pass `0x00000000`–`0x00FFFFFF` straight through without page-table translation while marking the region **Cache Inhibited (`CI = 1`)**.
* **`(5)` Disable `TT0` (`0x00000000`)**: Turns off Transparent Translation so page tables control address translation.
* **`(6)` Build & Load 1:1 Identity Page Table**: Allocates a 16-byte aligned, 512-entry single-level table in RAM (`IS = 8`, `TIA = 9`, `PS = 32 KB`, covering 16 MB). RAM (`0x00000000`–`0x00DFFFFF`) is mapped Read/Write and cacheable; ROM (`0x00E00000`–`0x00EFFFFF`) is marked **Write-Protected (`WP = 1`)** and **Cache-Inhibited (`CI = 1`)**; I/O (`0x00F00000`–`0x00FFFFFF`) is marked Read/Write and **Cache-Inhibited (`CI = 1`)**.
* **`(7)` Enable Page Translation (`TC = 0x80F89000`)**: Sets bit 31 (`E = 1`) of `TC` after flushing the Address Translation Cache (`PFLUSHA`), activating live hardware address translation.
* **`(8)` Disable Page Translation (`TC = 0x00000000`)**: Turns off paged address translation (`E = 0`).
* **`(0)` Exit to Monitor**: Resets `TC` and `TT0` to `0x00000000` and cleanly returns control to the `rosco_m68k` monitor or `roscoOS`.

---

## 4. Hands-On MMU Experiments (`A`–`F`)

### Experiment A: Virtual Page Remapping (Aliasing)
* **What it does**: Allocates two separate 32 KB physical RAM buffers (`phys_page_alpha` and `phys_page_beta`) with distinct strings, then rewrites Page Beta's descriptor in `page_table` to point to `phys_page_alpha` and executes `PFLUSHA`.
* **What it shows**:
  1. Logical addresses and physical RAM addresses are completely decoupled by the MMU.
  2. Two different virtual addresses can point to the exact same physical memory (the foundation of shared memory and memory-mapped I/O).
  3. Because the 68030 caches recent translations in its 22-entry **Address Translation Cache (ATC)**, modifying a page table in RAM has no effect until `PFLUSHA` invalidates stale ATC entries.

### Experiment B: Hardware Write-Protection Trap (`WP = 1`)
* **What it does**: Marks `phys_page_beta` Read-Only (`WP = 1`), installs a custom **Bus Error (Vector 2)** handler, and attempts a 32-bit write (`0xDEADBEEF`) to the protected page.
* **What it shows**:
  1. The 68030 MMU intercepts illegal writes in silicon before any write signal reaches physical RAM, leaving the buffer contents untouched.
  2. On a fault, the 68030 pushes a Format `$A`/`$B` stack frame containing the **Special Status Word (`SSW`)** (identifying read vs. write, transfer size, and Function Code) and the **Data Cycle Fault Address**.
  3. Clearing bit 8 (`DF`, Data Fault) in the stacked `SSW` allows `RTE` to skip the blocked bus cycle and resume execution cleanly.

### Experiment C: Demand Paging & Instruction Retry (`DT = 0`)
* **What it does**: Marks `phys_page_beta` as **Invalid (`DT = 0`)** to simulate an unallocated virtual page, then executes a write (`0xCAFEBABE`) to that address. Inside Vector 2, the fault handler populates the valid page descriptor in RAM, runs `PFLUSHA`, and leaves `DF = 1` in the stacked `SSW`.
* **What it shows**:
  1. How virtual-memory operating systems allocate pages lazily ("on demand") or swap pages in from disk only when a program first touches them.
  2. Leaving `DF = 1` upon `RTE` causes the 68030 hardware to automatically **re-run the exact bus cycle** that faulted, making the page fault completely invisible to the running code.

### Experiment D: User (`CRP`) vs. Supervisor (`SRP`) Privilege Isolation (`SRE = 1`)
* **What it does**: Enables the **Supervisor Root Pointer (`SRE = 1` in `TC`)**, loads separate translation tables into `SRP` (Supervisor) and `CRP` (User), and drops the CPU into **User Mode** (`SR` bit 13 = `0`). User code reads from a shared page, attempts an illegal write, and returns to Supervisor Mode via `TRAP #0`.
* **What it shows**:
  1. The 68030 hardware uses Function Codes (`FC = 5` for Supervisor Data, `FC = 1` for User Data) to automatically select between `SRP` and `CRP` on every memory access.
  2. Kernel code (`SRP`) retains full Read/Write access to memory structures while User-mode tasks (`CRP`) are restricted to Read-Only access on the exact same address.

### Experiment E: Sparse 2-Level Page Tree Walk (`TIA = 4`, `TIB = 5`)
* **What it does**: Reconfigures `TC` (`0x00F84500`) to slice the 24-bit address space into a 16-entry root table (`TIA = 4`, 1 MB per entry) pointing to 32-entry leaf tables (`TIB = 5`, 32 KB per page). Only the first 1 MB leaf table is allocated; the remaining 15 MB root entries are marked invalid.
* **What it shows**:
  1. Hardware `PTEST` walks **2 levels** (`Lvls:2, Inv:0`) for mapped addresses (`0x00080000`) and terminates early at **level 1** (`Lvls:1, Inv:1`) for unmapped regions (`0x00200000`).
  2. Multi-level trees eliminate the need to waste RAM on page descriptors for unused regions of a 32-bit address space.

### Experiment F: Virtual-Memory Task Context Switcher
* **What it does**: Creates two separate User-mode page tables (`task_a_table` and `task_b_table`) that both map the **exact same virtual address (`0x00020000`)** to different physical RAM pages (`phys_page_alpha` and `phys_page_beta`). The CPU switches between Task A and Task B in User Mode by swapping `CRP` and calling `PFLUSHA`.
* **What it shows**:
  1. Multiple processes can be compiled and linked to run at identical virtual addresses without colliding in physical RAM.
  2. A full virtual-memory context switch on the MC68030 requires only updating `CRP` and flushing User entries from the ATC, while the kernel's `SRP` mapping remains undisturbed.

---

## 5. Building & Uploading (`rosco_m68k`)

1. **Compile**: Run `make` in the project directory (requires `m68k-elf-rosco-gcc` and `rosco_m68k` support libraries).
2. **Transfer via C-Kermit**:
   * **To RAM & Run (ROM Monitor)**: Start `kermit -i -l /dev/tty.usbserial-XXXX -b 9600 -s mmu_explore.bin` after initiating Kermit receive on the board.
   * **To SD Card (`roscoOS`)**: Start Kermit receive in the shell (`kermit mmu_explore.bin`), escape C-Kermit (`Ctrl+\` then `C`), `set file type binary`, `send mmu_explore.bin`, and `connect` back.
