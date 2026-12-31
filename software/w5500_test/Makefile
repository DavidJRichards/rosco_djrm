CPU=68030
PROGRAM=w5500_test
SOURCES=main.c w5500_spi.c w5500_tcp.c w5500_dump.c
EXTRA_CFLAGS=--param=min-pagesize=0 -I. -Wno-unused-function
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk
