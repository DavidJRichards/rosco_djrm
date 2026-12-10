# rosco_m68k Built-In Symbol Constants

Reference of hardware, firmware, and exception vector symbols decoded by `Disass68kSymbolName()` on the **rosco_m68k Classic v2 (68030)**.

---

## 1. 680x0 CPU Exception Vectors (`$00000000–$000000BF`)

Addresses below `$000004C0` are automatically rendered as `dc.l` longwords with these labels:

| Address | Symbol | Description |
| :--- | :--- | :--- |
| `$00000000` | `VEC_RESET_SSP` | Initial Supervisor Stack Pointer on Reset |
| `$00000004` | `VEC_RESET_PC` | Initial Program Counter on Reset |
| `$00000008` | `VEC_BUS_ERROR` | Bus Error (`BERR`) |
| `$0000000C` | `VEC_ADDR_ERROR` | Address Error (unaligned word/long access) |
| `$00000010` | `VEC_ILLEGAL_INST` | Illegal Instruction |
| `$00000014` | `VEC_ZERO_DIV` | Zero Divide (`DIVU`/`DIVS`) |
| `$00000018` | `VEC_CHK` | `CHK` / `CHK2` Instruction |
| `$0000001C` | `VEC_TRAPV` | `TRAPV` / `cpTRAPcc` Overflow |
| `$00000020` | `VEC_PRIV_VIOL` | Privilege Violation |
| `$00000024` | `VEC_TRACE` | Trace Exception |
| `$00000028` | `VEC_LINE_A` | Line 1010 Emulator (`$Axxx`) |
| `$0000002C` | `VEC_LINE_F` | Line 1111 Emulator (`$Fxxx` / Coprocessor) |
| `$0000003C` | `VEC_UNINIT_INT` | Uninitialized Interrupt Vector |
| `$00000060` | `VEC_SPURIOUS_INT` | Spurious Interrupt |
| `$00000064` | `VEC_LEVEL1_INT` | Level 1 Interrupt Autovector |
| `$00000068` | `VEC_LEVEL2_INT` | Level 2 Interrupt Autovector |
| `$0000006C` | `VEC_LEVEL3_INT` | Level 3 Interrupt Autovector |
| `$00000070` | `VEC_LEVEL4_INT` | Level 4 Interrupt Autovector |
| `$00000074` | `VEC_LEVEL5_INT` | Level 5 Interrupt Autovector |
| `$00000078` | `VEC_LEVEL6_INT` | Level 6 Interrupt Autovector |
| `$0000007C` | `VEC_LEVEL7_NMI` | Level 7 Non-Maskable Interrupt |
| `$00000080` | `VEC_TRAP0` | `TRAP #0` Vector |
| `$000000B4` | `VEC_TRAP13` | `TRAP #13` Vector (BIOS) |
| `$000000B8` | `VEC_TRAP14_SYS` | `TRAP #14` Vector (rosco_m68k / XBIOS) |
| `$000000BC` | `VEC_TRAP15_E68K` | `TRAP #15` Vector (`easy68k` system calls) |

---

## 2. System Data Block (SDB) (`$00000400–$00000420`)

| Address | Symbol | Description |
| :--- | :--- | :--- |
| `$00000400` | `SDB_MAGIC` | SDB magic signature (`$B105D47A` / firmware ID) |
| `$00000404` | `SDB_STATUS` | System initialization status flags |
| `$00000408` | `SDB_RSRVD_408` | Reserved SDB field |
| `$0000040C` | `SDB_SYSFLAGS` | Hardware configuration & system flags |
| `$00000410` | `SDB_UPTIME_TICKS` | System tick counter (incremented by timer ISR) |
| `$00000414` | `SDB_MEMSIZE` | Total detected contiguous RAM size in bytes |
| `$00000418` | `SDB_UART_BASE` | Base address of primary console UART (`$00F00001` on Classic v2) |
| `$0000041C` | `SDB_CPU_INFO` | Detected CPU type & clock info |
| `$00000420` | `SDB_FW_VERSION` | Firmware version code |

---

## 3. Extension Function Pointers (EFP) (`$00000440–$00000490`)

Firmware jump table vectors used by user programs and `easy68k`:

| Address | Symbol | Routine / Purpose |
| :--- | :--- | :--- |
| `$00000440` | `EFP_PRINT` | Print null-terminated string |
| `$00000444` | `EFP_PRINTLN` | Print null-terminated string with CR/LF |
| `$00000448` | `EFP_PRINTCHAR` | Print single character |
| `$0000044C` | `EFP_HALT` | Halt CPU (`STOP #$2700`) |
| `$00000450` | `EFP_SENDCHAR` | Send raw byte to console UART |
| `$00000454` | `EFP_RECVCHAR` | Blocking read byte from console UART |
| `$00000458` | `EFP_CLRSCR` | Clear terminal/console screen |
| `$0000045C` | `EFP_MOVEXY` | Move cursor to `(X, Y)` |
| `$00000460` | `EFP_SETCURSOR` | Show or hide cursor |
| `$00000464` | `EFP_CHECKCHAR` | Non-blocking check for available input character |
| `$00000468` | `EFP_PROGLOAD` | Load binary program (serial/SD) |
| `$0000046C` | `EFP_SD_INIT` | Initialize SD card SPI interface |
| `$00000470` | `EFP_SD_READ` | Read 512-byte block from SD card |
| `$00000474` | `EFP_SD_WRITE` | Write 512-byte block to SD card |
| `$00000478` | `EFP_ATA_INIT` | Initialize IDE/ATA interface |
| `$0000047C` | `EFP_ATA_READ` | Read sector from IDE/ATA drive |
| `$00000480` | `EFP_ATA_WRITE` | Write sector to IDE/ATA drive |
| `$00000484` | `EFP_ATA_IDENT` | Identify IDE/ATA device |
| `$00000488` | `EFP_KBD_INIT` | Initialize PS/2 keyboard controller |
| `$0000048C` | `EFP_KBD_READ` | Read scancode/key from keyboard |
| `$00000490` | `EFP_PROG_EXIT` | Return control to firmware / shell |

---

## 4. XR68C681 DUART & Memory Map Regions (`$00E00000–$00F80000`)

On the **rosco_m68k Classic v2**, the onboard XR68C681 DUART is mapped at odd byte addresses starting at `$00F00001`:

| Address | Symbol | Read / Write Register |
| :--- | :--- | :--- |
| `$00F00001` | `DUART_MRA` | Mode Register A (`MR1A` / `MR2A`) |
| `$00F00003` | `DUART_SRA_CSRA` | Status Register A (R) / Clock Select Register A (W) |
| `$00F00005` | `DUART_CRA` | Command Register A (W) |
| `$00F00007` | `DUART_RBA_TBA` | Rx Holding Register A (R) / Tx Holding Register A (W) |
| `$00F00009` | `DUART_IPCR_ACR` | Input Port Change Reg (R) / Auxiliary Control Reg (W) |
| `$00F0000B` | `DUART_ISR_IMR` | Interrupt Status Reg (R) / Interrupt Mask Reg (W) |
| `$00F0000D` | `DUART_CUR_CTUR` | Counter/Timer Upper Byte |
| `$00F0000F` | `DUART_CLR_CTLR` | Counter/Timer Lower Byte |
| `$00F00011` | `DUART_MRB` | Mode Register B (`MR1B` / `MR2B`) |
| `$00F00013` | `DUART_SRB_CSRB` | Status Register B (R) / Clock Select Register B (W) |
| `$00F00015` | `DUART_CRB` | Command Register B (W) |
| `$00F00017` | `DUART_RBB_TBB` | Rx Holding Register B (R) / Tx Holding Register B (W) |
| `$00F00019` | `DUART_IVR` | Interrupt Vector Register |
| `$00F0001B` | `DUART_IP_OPCR` | Input Port (R) / Output Port Configuration Reg (W) |
| `$00F0001D` | `DUART_STARTCC_OPRSET` | Start Counter Command (R) / Output Port Bit Set (W) |
| `$00F0001F` | `DUART_STOPCC_OPRRST` | Stop Counter Command (R) / Output Port Bit Reset (W) |

### Base Memory Map Regions

| Address | Symbol | Region |
| :--- | :--- | :--- |
| `$00E00000` | `ROM_BASE` | Base of Flash ROM space |
| `$00F00000` | `IO_BASE` | Base of onboard Classic v2 I/O space |
| `$00F80000` | `EXP_IO_BASE` | Base of expansion bus I/O space |
