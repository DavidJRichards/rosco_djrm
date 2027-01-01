CPU=68030
PROGRAM=x3d
SOURCES=main.c xclock_gfx.c
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld
include $(XOSERA_M68K_API)/common_xosera_m68k.mk

include ../common_serial.mk