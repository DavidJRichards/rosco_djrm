#include <stdint.h>
#include <stdlib.h>
#include <easy68k/easy68k.h>
#include "disasm.h"

void kmain(void)
{
    uint32_t start_addr = 0x00E10000;
    uint32_t next_addr = start_addr;
    char input[40];

    e68Println("68030 Disassembler for rosco_m68k");
    e68Println("---------------------------------");

    while (1)
    {
        m68k_disasm(start_addr, &next_addr, 20);
        e68Print("\r\n[Enter] next 20, [hex addr] jump, [q] quit: ");
        e68ReadlnStr(input);

        if (input[0] == 'q' || input[0] == 'Q')
            break;
        else if (input[0] != '\0')
            start_addr = (uint32_t)strtol(input, NULL, 16) & ~1UL;
        else
            start_addr = next_addr;
    }
}
