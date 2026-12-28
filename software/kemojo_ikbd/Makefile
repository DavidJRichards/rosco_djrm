CPU=68000
PROGRAM=kemojo_ikbd
SOURCES=kmain.c ikbd_tsr_resident.S boot_nvram.c rosco_i2c.c rosco_delay.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=-DFATFS_INC_TIME_DATE_SUPPORT=1 --param=min-pagesize=0 -Wno-array-bounds
DEPLOY_BIN=roscode1.bin

include $(XOSERA_M68K_API)/common_xosera_m68k.mk

roscode1.bin: $(PROGRAM).bin
	cp -f $(PROGRAM).bin roscode1.bin

clean: clean_roscode1

.PHONY: clean_roscode1
clean_roscode1:
	rm -f roscode1.bin

include ../common_serial.mk
