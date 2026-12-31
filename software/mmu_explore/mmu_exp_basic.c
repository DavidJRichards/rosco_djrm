#include "mmu_exp_basic.h"
#include "mmu_hw.h"
#include <stdio.h>
#include <string.h>

uint32_t __attribute__((aligned(16))) page_table[PAGE_TABLE_COUNT];
uint8_t __attribute__((aligned(32768))) phys_page_alpha[PAGE_SIZE_BYTES];
uint8_t __attribute__((aligned(32768))) phys_page_beta[PAGE_SIZE_BYTES];

static bool table_initialized = false;

volatile uint8_t bus_error_caught = 0;
volatile uint8_t demand_page_mode = 0;
volatile uint16_t saved_ssw = 0;
volatile uint32_t saved_fault_addr = 0;
volatile uint32_t fault_page_desc_ptr = 0;
volatile uint32_t fault_page_phys_val = 0;

__asm__(".global bus_error_handler\n\t"
        "bus_error_handler:\n\t"
        "move.w (0x0A,%sp), saved_ssw\n\t"
        "move.l (0x10,%sp), saved_fault_addr\n\t"
        "move.b #1, bus_error_caught\n\t"
        "tst.b  demand_page_mode\n\t"
        "bne.s  1f\n\t"
        "bclr   #8, (0x0A,%sp)\n\t"
        "rte\n\t"
        "1:\n\t"
        "move.l %a0, -(%sp)\n\t"
        "move.l fault_page_desc_ptr, %a0\n\t"
        "move.l fault_page_phys_val, (%a0)\n\t"
        "pflusha\n\t"
        "move.l (%sp)+, %a0\n\t"
        "rte\n\t");

bool mmu_is_table_ready(void) {
    return table_initialized;
}

void mmu_setup_identity_table(void) {
    for (uint32_t i = 0; i < PAGE_TABLE_COUNT; i++) {
        uint32_t phys_addr = i * 32768UL;
        uint32_t flags = 0x00000001UL;
        if (phys_addr >= 0x00E00000UL) {
            flags |= (1UL << 6);
        }
        if (phys_addr >= 0x00E00000UL && phys_addr < 0x00F00000UL) {
            flags |= (1UL << 2);
        }
        page_table[i] = phys_addr | flags;
    }
    table_initialized = true;

    mmu_write_crp((0x7FFF0002ULL << 32) | (uint32_t)page_table);
    mmu_write_tc(0x00F89000UL);
    printf("Built 512-entry 1:1 page table at 0x%08lX.\r\n", (uint32_t)page_table);
}

void mmu_run_remap_experiment(void) {
    if (!table_initialized) {
        printf("Run option 6 first!\r\n");
        return;
    }
    mmu_write_tt0(0x00000000UL);
    mmu_write_tc(0x80F89000UL);

    uint32_t addr_a = (uint32_t)phys_page_alpha;
    uint32_t addr_b = (uint32_t)phys_page_beta;
    uint32_t idx_a = (addr_a >> 15) & 0x1FFU;
    uint32_t idx_b = (addr_b >> 15) & 0x1FFU;

    printf("\r\n--- Exp A: Virtual Page Remapping ---\r\n");
    page_table[idx_a] = addr_a | 0x01UL;
    page_table[idx_b] = addr_b | 0x01UL;
    mmu_flush_atc();

    strcpy((char *)phys_page_alpha, "Physical ALPHA");
    strcpy((char *)phys_page_beta, "Physical BETA");
    printf("[Before] Alpha: \"%s\" | Beta: \"%s\"\r\n", (char *)phys_page_alpha, (char *)phys_page_beta);

    page_table[idx_b] = addr_a | 0x01UL;
    mmu_flush_atc();
    printf("[Aliased Beta to Alpha] Beta reads: \"%s\"\r\n", (char *)phys_page_beta);

    page_table[idx_b] = addr_b | 0x01UL;
    mmu_flush_atc();
}

void mmu_run_write_protect_experiment(void) {
    if (!table_initialized) {
        printf("Run option 6 first!\r\n");
        return;
    }
    mmu_write_tt0(0x00000000UL);
    mmu_write_tc(0x80F89000UL);

    uint32_t addr_b = (uint32_t)phys_page_beta;
    uint32_t idx_b = (addr_b >> 15) & 0x1FFU;

    printf("\r\n--- Exp B: Write-Protection Trap ---\r\n");
    strcpy((char *)phys_page_beta, "Protected Data");
    page_table[idx_b] = addr_b | 0x05UL;
    mmu_flush_atc();

    uint32_t old_vec = *(volatile uint32_t *)0x008;
    *(volatile uint32_t *)0x008 = (uint32_t)bus_error_handler;

    bus_error_caught = 0;
    demand_page_mode = 0;
    *(volatile uint32_t *)addr_b = 0xDEADBEEFUL;

    *(volatile uint32_t *)0x008 = old_vec;
    page_table[idx_b] = addr_b | 0x01UL;
    mmu_flush_atc();

    if (bus_error_caught) {
        printf("[SUCCESS] Fault at 0x%08lX (SSW=0x%04X), Data: \"%s\"\r\n", saved_fault_addr, saved_ssw,
               (char *)phys_page_beta);
    }
}
