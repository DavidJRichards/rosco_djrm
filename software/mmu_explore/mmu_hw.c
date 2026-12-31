#include "mmu_hw.h"
#include <stdio.h>

void mmu_read_registers(mmu_state_t *state) {
    __asm__ volatile("pmove %%tc, %0\n\t"
                     "pmove %%crp, %1\n\t"
                     "pmove %%srp, %2\n\t"
                     "pmove %%tt0, %3\n\t"
                     "pmove %%tt1, %4\n\t"
                     "pmove %%psr, %5\n\t"
                     : "=m"(state->tc), "=m"(state->crp), "=m"(state->srp), "=m"(state->tt0), "=m"(state->tt1),
                       "=m"(state->mmusr)
                     :
                     : "memory");
}

void mmu_write_tt0(uint32_t val) {
    __asm__ volatile("pmove %0, %%tt0\n\t" : : "m"(val) : "memory");
}

void mmu_write_crp(uint64_t val) {
    __asm__ volatile("pmove %0, %%crp\n\t" : : "m"(val) : "memory");
}

void mmu_write_tc(uint32_t val) {
    __asm__ volatile("pflusha\n\t"
                     "pmove %0, %%tc\n\t"
                     :
                     : "m"(val)
                     : "memory");
}

void mmu_flush_atc(void) {
    __asm__ volatile("pflusha\n\t" : : : "memory");
}

uint16_t mmu_test_address(uint32_t logical_addr, bool is_write, bool is_supervisor) {
    uint16_t status = 0;
    uint32_t fc = is_supervisor ? 0x5UL : 0x1UL;
    uint8_t rw = is_write ? 1U : 0U;

    __asm__ volatile("movec %2, %%dfc\n\t"
                     "tst.b %3\n\t"
                     "beq.s 1f\n\t"
                     "ptestw %%dfc, (%1), #7\n\t"
                     "bra.s 2f\n\t"
                     "1:\n\t"
                     "ptestr %%dfc, (%1), #7\n\t"
                     "2:\n\t"
                     "pmove %%psr, %0\n\t"
                     : "=m"(status)
                     : "a"(logical_addr), "d"(fc), "d"(rw)
                     : "memory");
    return status;
}

static void decode_tc(uint32_t tc) {
    uint32_t page_size = 1UL << ((tc >> 20) & 0xFU);
    printf("  Translation Enabled (E): %s\r\n", (tc & (1UL << 31)) ? "YES" : "NO");
    printf("  Supervisor Root (SRE)  : %s\r\n", (tc & (1UL << 25)) ? "Enabled (uses SRP)" : "Disabled (uses CRP)");
    printf("  Function Code Lookup   : %s\r\n", (tc & (1UL << 24)) ? "Enabled" : "Disabled");
    printf("  Page Size (PS)         : %lu bytes\r\n", page_size);
    printf("  Initial Shift (IS)     : %lu bits\r\n", (tc >> 16) & 0xFU);
    printf("  Table Indices (TIA/B/C/D): %lu / %lu / %lu / %lu\r\n", (tc >> 12) & 0xFU, (tc >> 8) & 0xFU,
           (tc >> 4) & 0xFU, tc & 0xFU);
}

static void decode_rp(const char *name, uint64_t rp) {
    uint32_t upper = (uint32_t)(rp >> 32);
    uint32_t lower = (uint32_t)(rp & 0xFFFFFFFFULL);
    uint8_t dt = upper & 0x3U;
    uint16_t limit = (upper >> 16) & 0x7FFFU;
    bool is_lower_limit = (upper & (1UL << 31)) != 0;
    const char *dt_str = (dt == 0)   ? "Invalid"
                         : (dt == 1) ? "Page Descriptor"
                         : (dt == 2) ? "Valid 4-byte Table"
                                     : "Valid 8-byte Table";

    printf("%s: 0x%08lX_%08lX\r\n", name, upper, lower);
    printf("  Type: %s | Limit: 0x%04X (%s) | Table Base: 0x%08lX\r\n", dt_str, limit,
           is_lower_limit ? "Lower" : "Upper", lower & 0xFFFFFFF0UL);
}

static void decode_tt(const char *name, uint32_t tt) {
    bool enabled = (tt & (1UL << 15)) != 0;
    uint32_t base = tt & 0xFF000000UL;
    uint32_t mask = (tt << 8) & 0xFF000000UL;
    printf("%s: 0x%08lX [%s] Base: 0x%08lX Mask: 0x%08lX CI: %d R/W: %d\r\n", name, tt,
           enabled ? "ENABLED" : "disabled", base, mask, (tt & (1UL << 10)) ? 1 : 0, (tt & (1UL << 9)) ? 1 : 0);
}

void mmu_print_dump(void) {
    mmu_state_t mmu;
    mmu_read_registers(&mmu);

    printf("\r\n--- Current MMU Registers ---\r\n");
    printf("TC  : 0x%08lX\r\n", mmu.tc);
    decode_tc(mmu.tc);
    decode_rp("CRP ", mmu.crp);
    decode_rp("SRP ", mmu.srp);
    decode_tt("TT0 ", mmu.tt0);
    decode_tt("TT1 ", mmu.tt1);
}

void mmu_print_ptest(uint32_t addr, bool is_write, bool is_sup) {
    uint16_t st = mmu_test_address(addr, is_write, is_sup);
    printf("PTEST %s %s 0x%08lX -> MMUSR: 0x%04X [BusErr:%d Limit:%d Sup:%d WP:%d Inv:%d Mod:%d Transp:%d Lvls:%d]\r\n",
           is_sup ? "SUP" : "USR", is_write ? "W" : "R", addr, st, (st >> 15) & 1U, (st >> 14) & 1U, (st >> 13) & 1U,
           (st >> 11) & 1U, (st >> 10) & 1U, (st >> 9) & 1U, (st >> 6) & 1U, st & 0x7U);
}
