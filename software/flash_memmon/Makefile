CPU=68000
PROGRAM=flash_memmon
SOURCES=main.c ../common/rosco_args.c
EXTRA_LIBS=-lsst_flash -lsdfat
EXTRA_CFLAGS=--param=min-pagesize=0 -Wno-unused-function
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk
