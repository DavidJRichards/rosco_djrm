#ifndef ROSCO_MEM_MAP_H
#define ROSCO_MEM_MAP_H

/* Shared upper-DRAM staging buffer for Kermit RX/TX, binary execution, and chain-loading.
 * Sits safely above xtui _bss_end (~0x0008A376) and well below TSR / stack (~0x004EF000). */
#ifndef ROSCO_STAGE_ADDR
#define ROSCO_STAGE_ADDR      0x00100000
#endif

#ifndef ROSCO_STAGE_MAX_BYTES
#define ROSCO_STAGE_MAX_BYTES 0x00080000
#endif

#endif /* ROSCO_MEM_MAP_H */
