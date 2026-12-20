OUTPUT_FORMAT("elf32-m68k")
OUTPUT_ARCH(m68k)
ENTRY(_rom_start)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x00E50000, LENGTH = 192K
    RAM (rwx) : ORIGIN = 0x00028000, LENGTH = 256K
}

/* rosco_m68k System Data Block & Extension Function Pointer (EFP) addresses */
PROVIDE(_SDB_MAGIC        = 0x00000400);
PROVIDE(_SDB_MEM_SIZE     = 0x00000414);
PROVIDE(SDB_MEMSIZE       = 0x00000414);
PROVIDE(_EFP_PRINT        = 0x00000480);
PROVIDE(_EFP_PRINTLN      = 0x00000484);
PROVIDE(_EFP_PRINTCHAR    = 0x00000488);
PROVIDE(_EFP_HALT         = 0x0000048C);
PROVIDE(_EFP_PROG_EXIT    = 0x00000490);
PROVIDE(_EFP_INPUTCHAR    = 0x00000494);
PROVIDE(_EFP_CHECKINPUT   = 0x00000498);
PROVIDE(_EFP_CHECKCHAR    = 0x00000498);
PROVIDE(_EFP_RECVCHAR     = 0x00000494);
PROVIDE(_EFP_CLRSCR       = 0x0000049C);
PROVIDE(_EFP_SETCURSOR    = 0x000004A0);
PROVIDE(_EFP_GETCURSOR    = 0x000004A4);
PROVIDE(_EFP_SD_INIT      = 0x000004A8);
PROVIDE(_EFP_SD_READ      = 0x000004AC);
PROVIDE(_EFP_SD_WRITE     = 0x000004B0);
PROVIDE(_EFP_SD_REG       = 0x000004B4);

SECTIONS
{
    .text 0x00E50000 :
    {
        *(.text.romboot)
        *(.text*)
        *(CODE*)
        *(.rodata*)
        . = ALIGN(4);
        _etext = .;
    } > ROM

    .data 0x00028000 : AT(_etext)
    {
        _data_start = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM

    .bss :
    {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > RAM

    _end = .;
}
