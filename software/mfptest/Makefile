CPU=68030
PROGRAM=mfptest
SOURCES=main.c rosco_mfp.c
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

#include $(ROSCO_M68K_DIR)/code/software/libs/software.mk
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld
include $(XOSERA_M68K_API)/common_xosera_m68k.mk


PORT     := /dev/cu.usbserial-2130
BAUD     := 115200
SEND_CMD := ../tools/send_serial_cmd.py

.PHONY: sd upload term

sd: $(PROGRAM).bin
	python3 $(SEND_CMD) $(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

upload: $(PROGRAM).bin
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

term:
	kermit -i -l $(PORT) -b $(BAUD) -c
