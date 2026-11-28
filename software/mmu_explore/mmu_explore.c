#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <machine.h>
#include "mmu_hw.h"
#include "mmu_exp_basic.h"
#include "mmu_exp_advanced.h"
#include "mmu_exp_tasks.h"

#define LINE_BUF_SIZE 32

void __attribute__((interrupt)) fline_trap_handler(void) {
    printf("\r\n[!] F-Line Exception: CPU appears to be a 68EC030 (no MMU).\r\n");
    _WARM_BOOT();
}

static uint32_t parse_hex(const char *s) {
    uint32_t val = 0;
    while (*s != '\0') {
        char c = *s++;
        uint32_t nibble;
        if (c >= '0' && c < ':') {
            nibble = (uint32_t)(c - '0');
        } else if (c >= 'a' && c < 'g') {
            nibble = (uint32_t)(c - 'a' + 10);
        } else if (c >= 'A' && c < 'G') {
            nibble = (uint32_t)(c - 'A' + 10);
        } else {
            continue;
        }
        val = (val << 4) | nibble;
    }
    return val;
}

static void read_line(char *buf, size_t max_len) {
    size_t idx = 0;
    while (idx + 1 < max_len) {
        char c = mcReadchar();
        if (c == '\r' || c == '\n') {
            printf("\r\n");
            break;
        }
        if ((c == '\b' || c == 0x7F) && idx > 0) {
            idx--;
            printf("\b \b");
            continue;
        }
        if (c >= 0x20 && c < 0x7F) {
            buf[idx++] = c;
            mcPrintchar(c);
        }
    }
    buf[idx] = '\0';
}

static void print_menu(void) {
    printf("\r\n=== MC68030 MMU Interactive Explorer ===\r\n");
    printf("  (1) Dump MMU registers (TC, CRP, SRP, TT0, TT1)\r\n");
    printf("  (2) Run PTEST on standard rosco regions (RAM / ROM / I/O)\r\n");
    printf("  (3) Probe custom hex address with PTEST\r\n");
    printf("  (4) Enable TT0 for 0x00xxxxxx (Cache-Inhibited, 0x00008507)\r\n");
    printf("  (5) Disable TT0 (0x00000000)\r\n");
    printf("  (6) Build & load 1:1 Identity Page Table into CRP\r\n");
    printf("  (7) Enable Page Translation (TC = 0x80F89000)\r\n");
    printf("  (8) Disable Page Translation (TC = 0x00000000)\r\n");
    printf("  (A) Experiment A: Virtual Page Remapping (Alias Beta to Alpha)\r\n");
    printf("  (B) Experiment B: Write-Protection Bus Error Trap (WP=1)\r\n");
    printf("  (C) Experiment C: Demand Paging & Instruction Retry (DT=0)\r\n");
    printf("  (D) Experiment D: User (CRP) vs Supervisor (SRP) Split (SRE=1)\r\n");
    printf("  (E) Experiment E: 2-Level Page Tree Walk (TIA=4, TIB=5)\r\n");
    printf("  (F) Experiment F: Virtual-Memory Task Context Switch\r\n");
    printf("  (0) Exit to rosco monitor\r\n");
    printf("Select option: ");
}

void kmain(void) {
    char line[LINE_BUF_SIZE];
    *(volatile uint32_t *)0x02C = (uint32_t)fline_trap_handler;

    while (true) {
        print_menu();
        read_line(line, sizeof(line));

        switch (line[0]) {
            case '1':
                mmu_print_dump();
                break;
            case '2':
                printf("\r\n--- Standard Region Probes ---\r\n");
                mmu_print_ptest(0x00000000UL, false, true);
                mmu_print_ptest(0x00080000UL, true,  true);
                mmu_print_ptest(0x00E00000UL, true,  true);
                mmu_print_ptest(0x00F00000UL, true,  true);
                mmu_print_ptest(0x01000000UL, false, true);
                break;
            case '3': {
                printf("Enter hex address (e.g. 00F00000): 0x");
                read_line(line, sizeof(line));
                uint32_t addr = parse_hex(line);
                mmu_print_ptest(addr, false, true);
                mmu_print_ptest(addr, true,  true);
                break;
            }
            case '4':
                mmu_write_tt0(0x00008507UL);
                printf("TT0 set to 0x00008507.\r\n");
                break;
            case '5':
                mmu_write_tt0(0x00000000UL);
                printf("TT0 disabled (0x00000000).\r\n");
                break;
            case '6':
                mmu_setup_identity_table();
                break;
            case '7':
                if (!mmu_is_table_ready()) {
                    printf("Run option 6 first!\r\n");
                } else {
                    mmu_write_tc(0x80F89000UL);
                    printf("Page translation ENABLED (TC = 0x80F89000).\r\n");
                }
                break;
            case '8':
                mmu_write_tc(0x00000000UL);
                printf("Page translation DISABLED (TC = 0x00000000).\r\n");
                break;
            case 'a':
            case 'A':
                mmu_run_remap_experiment();
                break;
            case 'b':
            case 'B':
                mmu_run_write_protect_experiment();
                break;
            case 'c':
            case 'C':
                mmu_run_demand_paging_experiment();
                break;
            case 'd':
            case 'D':
                mmu_run_user_supervisor_experiment();
                break;
            case 'e':
            case 'E':
                mmu_run_two_level_tree_experiment();
                break;
            case 'f':
            case 'F':
                mmu_run_task_switch_experiment();
                break;
            case '0':
                mmu_write_tc(0x00000000UL);
                mmu_write_tt0(0x00000000UL);
                printf("MMU reset and disabled. Returning to monitor...\r\n");
                return;
            default:
                printf("Unknown option.\r\n");
                break;
        }
    }
}
