#ifndef MMU_EXP_BASIC_H
#define MMU_EXP_BASIC_H

#include <stdint.h>
#include <stdbool.h>

#define PAGE_TABLE_COUNT 512
#define PAGE_SIZE_BYTES  32768

extern uint32_t page_table[PAGE_TABLE_COUNT];
extern uint8_t phys_page_alpha[PAGE_SIZE_BYTES];
extern uint8_t phys_page_beta[PAGE_SIZE_BYTES];

extern volatile uint8_t bus_error_caught;
extern volatile uint8_t demand_page_mode;
extern volatile uint16_t saved_ssw;
extern volatile uint32_t saved_fault_addr;
extern volatile uint32_t fault_page_desc_ptr;
extern volatile uint32_t fault_page_phys_val;

extern void bus_error_handler(void);

bool mmu_is_table_ready(void);
void mmu_setup_identity_table(void);
void mmu_run_remap_experiment(void);
void mmu_run_write_protect_experiment(void);

#endif
