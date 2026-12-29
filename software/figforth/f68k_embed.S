    .section .text.forth_arena, "ax"
    .global forth_arena_pad
forth_arena_pad:
    .space 0x6000, 0

    .section .rodata
    .align 4
    .global f68k_core_bin
f68k_core_bin:
    .incbin "f68k_core.bin"
f68k_core_bin_end:

    .align 4
    .global f68k_core_bin_size
f68k_core_bin_size:
    .long f68k_core_bin_end - f68k_core_bin
