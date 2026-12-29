CPU=68030
PROGRAM=figforth
VASM=vasmm68k_mot
SOURCES=f68k_embed.S forth_bridge.c forth_scr_edit.c
EXTRA_CFLAGS=-DFATFS_INC_TIME_DATE_SUPPORT=1 --param=min-pagesize=0 -Wno-unused-function
EXTRA_LIBS=-lsdfat
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

include $(XOSERA_M68K_API)/common_xosera_m68k.mk

f68k_core.bin: f68k_rosco.asm
	$(VASM) -quiet -m68000 -Fbin -L f68k_rosco.lst -o $@ $<

f68k_embed.o: f68k_core.bin

include ../common_serial.mk

clean: clean_forth_core

.PHONY: clean_forth_core
clean_forth_core:
	rm -f f68k_core.bin
