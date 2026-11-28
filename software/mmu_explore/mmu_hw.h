#ifndef MMU_HW_H
#define MMU_HW_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint64_t crp;
    uint64_t srp;
    uint32_t tc;
    uint32_t tt0;
    uint32_t tt1;
    uint16_t mmusr;
} mmu_state_t;

void mmu_read_registers(mmu_state_t *state);
void mmu_write_tt0(uint32_t val);
void mmu_write_crp(uint64_t val);
void mmu_write_tc(uint32_t val);
void mmu_flush_atc(void);
uint16_t mmu_test_address(uint32_t logical_addr, bool is_write, bool is_supervisor);

void mmu_print_dump(void);
void mmu_print_ptest(uint32_t addr, bool is_write, bool is_sup);

#endif
