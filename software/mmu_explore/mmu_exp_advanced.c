#include "mmu_exp_advanced.h"
#include "mmu_exp_basic.h"
#include "mmu_hw.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define L1_ROOT_COUNT 16
#define L2_LEAF_COUNT 32

static uint32_t __attribute__((aligned(16))) user_page_table[PAGE_TABLE_COUNT];
static uint32_t __attribute__((aligned(16))) l1_root_table[L1_ROOT_COUNT];
static uint32_t __attribute__((aligned(16))) l2_leaf_table[L2_LEAF_COUNT];

extern uint32_t run_in_user_mode(uint32_t target_addr, uint32_t write_val);
extern void trap0_return_supervisor(void);

__asm__(".global run_in_user_mode\n\t"
        "run_in_user_mode:\n\t"
        "move.l 4(%sp), %a0\n\t"
        "move.l 8(%sp), %d1\n\t"
        "move.l %sp, %a1\n\t"
        "move.l %a1, %usp\n\t"
        "andi.w #0xDFFF, %sr\n\t"
        "move.l (%a0), %d0\n\t"
        "move.l %d1, (%a0)\n\t"
        "trap   #0\n\t"
        "rts\n\t"
        ".global trap0_return_supervisor\n\t"
        "trap0_return_supervisor:\n\t"
        "ori.w  #0x2000, (%sp)\n\t"
        "rte\n\t");

static void write_srp(uint64_t val) {
    __asm__ volatile("pmove %0, %%srp\n\t" : : "m"(val) : "memory");
}

void mmu_run_demand_paging_experiment(void) {
    if (!mmu_is_table_ready()) {
        printf("Run option 6 first!\r\n");
        return;
    }
    mmu_write_tt0(0x00000000UL);
    mmu_write_tc(0x80F89000UL);

    uint32_t addr_b = (uint32_t)phys_page_beta;
    uint32_t idx_b = (addr_b >> 15) & 0x1FFU;

    printf("\r\n--- Exp C: Demand Paging & Retry ---\r\n");
    *(volatile uint32_t *)addr_b = 0x11111111UL;
    page_table[idx_b] = 0x00000000UL;
    mmu_flush_atc();

    fault_page_desc_ptr = (uint32_t)&page_table[idx_b];
    fault_page_phys_val = addr_b | 0x01UL;
    bus_error_caught = 0;
    demand_page_mode = 1;

    uint32_t old_vec = *(volatile uint32_t *)0x008;
    *(volatile uint32_t *)0x008 = (uint32_t)bus_error_handler;

    *(volatile uint32_t *)addr_b = 0xCAFEBABEUL;

    *(volatile uint32_t *)0x008 = old_vec;
    demand_page_mode = 0;

    printf("[SUCCESS] Fault at 0x%08lX mapped on demand; value = 0x%08lX\r\n", saved_fault_addr,
           *(volatile uint32_t *)addr_b);
}

void mmu_run_user_supervisor_experiment(void) {
    if (!mmu_is_table_ready()) {
        printf("Run option 6 first!\r\n");
        return;
    }
    printf("\r\n--- Exp D: User (CRP) vs Supervisor (SRP) ---\r\n");
    memcpy(user_page_table, page_table, sizeof(page_table));

    uint32_t addr_b = (uint32_t)phys_page_beta;
    uint32_t idx_b = (addr_b >> 15) & 0x1FFU;
    *(volatile uint32_t *)addr_b = 0x12345678UL;

    user_page_table[idx_b] = addr_b | 0x05UL;
    page_table[idx_b] = addr_b | 0x01UL;

    write_srp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)user_page_table);
    mmu_write_tt0(0x00000000UL);
    mmu_write_tc(0x82F89000UL);

    mmu_print_ptest(addr_b, true, true);
    mmu_print_ptest(addr_b, true, false);

    uint32_t old_vec = *(volatile uint32_t *)0x008;
    uint32_t old_trap0 = *(volatile uint32_t *)0x080;
    *(volatile uint32_t *)0x008 = (uint32_t)bus_error_handler;
    *(volatile uint32_t *)0x080 = (uint32_t)trap0_return_supervisor;

    bus_error_caught = 0;
    demand_page_mode = 0;
    uint32_t user_read = run_in_user_mode(addr_b, 0xBAD0F00DUL);

    *(volatile uint32_t *)0x008 = old_vec;
    *(volatile uint32_t *)0x080 = old_trap0;

    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
    mmu_write_tc(0x80F89000UL);

    printf("User Read: 0x%08lX | User Write Blocked: %s (FC=%u) | Value: 0x%08lX\r\n", user_read,
           bus_error_caught ? "YES" : "NO", saved_ssw & 0x7U, *(volatile uint32_t *)addr_b);
}

void mmu_run_two_level_tree_experiment(void) {
    printf("\r\n--- Exp E: 2-Level Page Tree (TIA=4, TIB=5) ---\r\n");

    /* Disable live translation before swapping CRP to a partial 1 MB tree */
    mmu_write_tc(0x00000000UL);
    mmu_write_tt0(0x00000000UL);

    for (uint32_t i = 0; i < L1_ROOT_COUNT; i++) {
        l1_root_table[i] = 0x00000000UL;
    }
    for (uint32_t j = 0; j < L2_LEAF_COUNT; j++) {
        l2_leaf_table[j] = (j * 32768UL) | 0x01UL;
    }
    l1_root_table[0] = (uint32_t)l2_leaf_table | 0x02UL;

    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)l1_root_table);
    mmu_write_tc(0x00F84500UL); /* E=0, PS=15, IS=8, TIA=4, TIB=5 */

    printf("Probing mapped 0x00080000 (expects Lvls:2, Inv:0):\r\n  ");
    mmu_print_ptest(0x00080000UL, false, true);

    printf("Probing unmapped 0x00200000 (expects Lvls:1, Inv:1):\r\n  ");
    mmu_print_ptest(0x00200000UL, false, true);

    /* Restore 1-level table if previously built */
    if (mmu_is_table_ready()) {
        mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
        mmu_write_tc(0x00F89000UL);
    }
}
