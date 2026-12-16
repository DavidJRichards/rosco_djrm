CPU=68000
PROGRAM=kemojo_ikbd
SOURCES=kmain.c ikbd_tsr_resident.S boot_nvram.c rosco_i2c.c rosco_delay.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

include $(XOSERA_M68K_API)/common_xosera_m68k.mk

PORT     ?= /dev/cu.usbserial-2130
BAUD     ?= 115200
SEND_CMD ?= ../tools/send_serial_cmd.py

.PHONY: sd upload term

roscode1.bin: $(PROGRAM).bin
	cp -f $(PROGRAM).bin roscode1.bin

sd: roscode1.bin
	python3 $(SEND_CMD) $(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s roscode1.bin

upload: roscode1.bin
	kermit -i -l $(PORT) -b $(BAUD) -s roscode1.bin

term:
	kermit -i -l $(PORT) -b $(BAUD) -c