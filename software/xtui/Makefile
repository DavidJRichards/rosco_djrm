CPU=68030
PROGRAM=xtui
SOURCES=main.c xtui.c xtui_edit.c exec_hook.S
EXTRA_CFLAGS=-DFATFS_INC_TIME_DATE_SUPPORT=1 --param=min-pagesize=0 -Wno-array-bounds
EXTRA_LIBS=-lsdfat
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk
