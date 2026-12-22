CPU=68030
PROGRAM=xtui
SOURCES=main.c xtui.c exec_hook.S
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds -I$(XOSERA_M68K_API)
EXTRA_LIBS=-leasy68k -lsdfat
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk