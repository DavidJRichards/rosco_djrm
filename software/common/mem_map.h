#ifndef ROSCO_MEM_MAP_H
#define ROSCO_MEM_MAP_H

#ifdef __ASSEMBLER__
#define _MEM_U32(x) x
#else
#define _MEM_U32(x) x##UL
#endif

/* Firmware Extension Function Pointer (EFP) used when a loaded .BIN exits */
#ifndef ROSCO_EFP_PROG_EXIT
#define ROSCO_EFP_PROG_EXIT _MEM_U32(0x00000490)
#endif

/* Shared argc/argv command-line argument block in unused low RAM (0x00000500..0x00000643),
 * safely above EFP table (0x00000420..0x000004B8) and below _RUN_ADDRESS (0x00002000). */
#ifndef ROSCO_ARGS_ADDR
#define ROSCO_ARGS_ADDR _MEM_U32(0x00000500)
#endif

/* Shared upper-DRAM staging buffer for Kermit RX/TX, binary execution, and chain-loading.
 * Sits safely above xtui _bss_end (~0x0008A376) and well below TSR / stack (~0x004EF000). */
#ifndef ROSCO_STAGE_ADDR
#define ROSCO_STAGE_ADDR _MEM_U32(0x00100000)
#endif

#ifndef ROSCO_STAGE_MAX_BYTES
#define ROSCO_STAGE_MAX_BYTES _MEM_U32(0x00080000)
#endif

/* Resident XTUI Flash ROM Service API ("XAPI" v1.0) vector table */
#ifndef ROSCO_XTUI_ROM_BASE_ADDR
#define ROSCO_XTUI_ROM_BASE_ADDR _MEM_U32(0x00E70000)
#endif

#ifndef ROSCO_XTUI_ROM_API_ADDR
#define ROSCO_XTUI_ROM_API_ADDR _MEM_U32(0x00E70008)
#endif

#ifndef ROSCO_XTUI_ROM_RAM_ADDR
#define ROSCO_XTUI_ROM_RAM_ADDR _MEM_U32(0x00060000)
#endif

#ifndef ROSCO_XTUI_ROM_RAM_SIZE
#define ROSCO_XTUI_ROM_RAM_SIZE _MEM_U32(0x00068000)
#endif

#ifndef ROSCO_XTUI_ROM_STACK_TOP
#define ROSCO_XTUI_ROM_STACK_TOP (ROSCO_XTUI_ROM_RAM_ADDR + ROSCO_XTUI_ROM_RAM_SIZE)
#endif

#endif /* ROSCO_MEM_MAP_H */
