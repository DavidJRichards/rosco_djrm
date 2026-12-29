OUTPUT_FORMAT("elf32-m68k")
OUTPUT_ARCH(m68k)
ENTRY(_start)

MEMORY
{
    FORTH16 (rwx) : ORIGIN = 0x00002000, LENGTH = 0x00006000
    RAM32   (rwx) : ORIGIN = 0x00008000, LENGTH = 0x00078000
}

PROVIDE(_SDB_MAGIC      = 0x00000400);
PROVIDE(_TIMER_100HZ    = 0x0000040C);
PROVIDE(_SDB_MEM_SIZE   = 0x00000414);
PROVIDE(SDB_MEMSIZE     = 0x00000414);
PROVIDE(_EFP_PRINT      = 0x00000480);
PROVIDE(_EFP_PRINTLN    = 0x00000484);
PROVIDE(_EFP_PRINTCHAR  = 0x00000488);
PROVIDE(_EFP_HALT       = 0x0000048C);
PROVIDE(_EFP_PROG_EXIT  = 0x00000490);
PROVIDE(_EFP_INPUTCHAR  = 0x00000494);
PROVIDE(_EFP_CHECKINPUT = 0x00000498);
PROVIDE(_EFP_CHECKCHAR  = 0x00000498);
PROVIDE(_EFP_RECVCHAR   = 0x00000494);
PROVIDE(_EFP_CLRSCR     = 0x0000049C);
PROVIDE(_EFP_SETCURSOR  = 0x000004A0);
PROVIDE(_EFP_GETCURSOR  = 0x000004A4);
PROVIDE(_EFP_SD_INIT    = 0x000004A8);
PROVIDE(_EFP_SD_READ    = 0x000004AC);
PROVIDE(_EFP_SD_WRITE   = 0x000004B0);
PROVIDE(_EFP_SD_REG     = 0x000004B4);

SECTIONS
{
    .forth16 0x00002000 :
    {
        _start = .;
        *(forth16*)
        . = ALIGN(4);
        _forth16_end = .;
    } > FORTH16

    .text 0x00008000 :
    {
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > RAM32

    .data :
    {
        *(.data*)
        . = ALIGN(4);
    } > RAM32

    .bss :
    {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > RAM32

    _end = .;
}
