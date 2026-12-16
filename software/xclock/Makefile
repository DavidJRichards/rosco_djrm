CPU=68030
PROGRAM=xclock
SOURCES=main.c xclock_gfx.c xclock_log.c rosco_i2c.c rosco_rtc_ee.c rosco_ds18b20.c rosco_log.c rosco_parallel.c rosco_delay.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

include $(XOSERA_M68K_API)/common_xosera_m68k.mk


PORT     ?= /dev/cu.usbserial-2130
BAUD     ?= 115200
SEND_CMD ?= ../tools/send_serial_cmd.py

.PHONY: upload sd term

upload: $(PROGRAM).bin
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

sd: $(PROGRAM).bin
	python3 $(SEND_CMD) $(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

term:
	kermit -i -l $(PORT) -b $(BAUD) -c
