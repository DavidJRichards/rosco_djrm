PROGRAM=xview
SOURCES=xview.c
EXTRA_LIBS=-lsdfat

include $(XOSERA_M68K_API)/common_xosera_m68k.mk

SERIAL = /dev/tty.usbserial-2130
BAUD   = 115200

.PHONY: upload sd-upload sd term

PORT      ?= /dev/cu.usbserial-2130
BAUD      ?= 115200
ASCII_XFR ?= /opt/homebrew/Cellar/minicom/2.11.1/bin/ascii-xfr

PORT ?= /dev/cu.usbserial-2130
BAUD ?= 115200

sd: $(PROGRAM).bin
	@python3 -c 'import os,termios,time; fd=os.open("$(PORT)",os.O_RDWR|os.O_NOCTTY); a=termios.tcgetattr(fd); a[4]=a[5]=termios.B115200; termios.tcsetattr(fd,termios.TCSANOW,a); [os.write(fd,bytes([b])) or time.sleep(0.005) for b in b"rx\r"]; os.close(fd)'
	@sleep 0.4
	kermit  -i -l $(PORT) -b $(BAUD) -s $(PROGRAM).bin

# Transfer straight to RAM (0x80000) via ROM bootloader and run immediately
upload: $(PROGRAM).bin
	kermit -i -l $(SERIAL) -b $(BAUD) -s $(PROGRAM).bin

term:
	kermit -l $(SERIAL) -b $(BAUD) -c
