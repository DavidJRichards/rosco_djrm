CPU=68030
PROGRAM=mouse_demo
SOURCES=main.c xclock_gfx.c
MOUSE_LIB=../libikbd_mouse
EXTRA_LIBS=$(MOUSE_LIB)/libikbd_mouse.a
EXTRA_CFLAGS+=-I$(MOUSE_LIB)/include --param=min-pagesize=0 -Wno-array-bounds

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
