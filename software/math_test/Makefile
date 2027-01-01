CPU=68030
PROGRAM=math_test
SOURCES=main.c
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld
include $(XOSERA_M68K_API)/common_xosera_m68k.mk

PORT     := /dev/cu.usbserial-2130
BAUD     := 115200
SEND_CMD := ../tools/send_serial_cmd.py
.PHONY: sd go upload term

sd: $(PROGRAM).bin
	python3 $(SEND_CMD) $(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin
	
go: $(PROGRAM).bin
	python3 $(SEND_CMD) $(PORT) "rx" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin
	python3 $(SEND_CMD) $(PORT) "go" 5

upload: $(PROGRAM).bin
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

term:
	kermit -i -l $(PORT) -b $(BAUD) -c
