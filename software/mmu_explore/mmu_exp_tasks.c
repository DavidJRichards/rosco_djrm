#include "mmu_exp_tasks.h"
#include "mmu_exp_basic.h"
#include "mmu_hw.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SHARED_VIRTUAL_ADDR 0x00020000UL
#define SHARED_PAGE_INDEX   (SHARED_VIRTUAL_ADDR >> 15) /* Index 4 = 128 KB */

static uint32_t __attribute__((aligned(16))) task_a_table[PAGE_TABLE_COUNT];
static uint32_t __attribute__((aligned(16))) task_b_table[PAGE_TABLE_COUNT];

static void write_srp(uint64_t val) {
    __asm__ volatile ("pmove %0, %%srp\n\t" : : "m"(val) : "memory");
}

/*
 * Helper defined in mmu_exp_advanced.c:
 * Drops into User Mode (FC=1), reads & writes target_addr, and returns via TRAP #0.
 */
extern uint32_t run_in_user_mode(uint32_t target_addr, uint32_t write_val);
extern void trap0_return_supervisor(void);

void mmu_run_task_switch_experiment(void) {
    if (!mmu_is_table_ready()) {
        printf("Run option 6 first!\r\n");
        return;
    }

    printf("\r\n--- Experiment F: Virtual-Memory Task Context Switch ---\r\n");

    /* Start both Task A and Task B from our 1:1 base map */
    memcpy(task_a_table, page_table, sizeof(page_table));
    memcpy(task_b_table, page_table, sizeof(page_table));

    uint32_t phys_a = (uint32_t)phys_page_alpha;
    uint32_t phys_b = (uint32_t)phys_page_beta;

    /* Map the SAME virtual address (0x00020000) to DIFFERENT physical pages! */
    task_a_table[SHARED_PAGE_INDEX] = phys_a | 0x01UL;
    task_b_table[SHARED_PAGE_INDEX] = phys_b | 0x01UL;

    /* Pre-fill distinct physical values so we can verify initial isolation */
    *(volatile uint32_t *)phys_a = 0xAAAAAAAAUL;
    *(volatile uint32_t *)phys_b = 0xBBBBBBBBUL;

    /* Keep Supervisor mapped via SRP, and switch User CRP between Task A & Task B */
    write_srp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
    mmu_write_tt0(0x00000000UL);

    uint32_t old_trap0 = *(volatile uint32_t *)0x080;
    *(volatile uint32_t *)0x080 = (uint32_t)trap0_return_supervisor;

    /* --- Context Switch to Task A --- */
    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)task_a_table);
    mmu_write_tc(0x82F89000UL); /* E=1 | SRE=1 | PFLUSHA */
    uint32_t task_a_saw = run_in_user_mode(SHARED_VIRTUAL_ADDR, 0x11112222UL);

    /* --- Context Switch to Task B (swap CRP + flush ATC) --- */
    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)task_b_table);
    mmu_flush_atc();
    uint32_t task_b_saw = run_in_user_mode(SHARED_VIRTUAL_ADDR, 0x33334444UL);

    /* Restore single-table CRP mode */
    *(volatile uint32_t *)0x080 = old_trap0;
    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
    mmu_write_tc(0x80F89000UL);

    printf("Virtual Address 0x%08lX mapped to:\r\n", SHARED_VIRTUAL_ADDR);
    printf("  Task A -> Phys 0x%08lX | Read: 0x%08lX | Wrote: 0x%08lX\r\n",
           phys_a, task_a_saw, *(volatile uint32_t *)phys_a);
    printf("  Task B -> Phys 0x%08lX | Read: 0x%08lX | Wrote: 0x%08lX\r\n",
           phys_b, task_b_saw, *(volatile uint32_t *)phys_b);
}
