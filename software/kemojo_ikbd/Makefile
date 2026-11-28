# Make kemojo_tsr for rosco_m68k
#
# Copyright (c) 2020-2022 Ross Bamford and contributors
# See LICENSE

ROSCO_M68K_DEFAULT_DIR=../../..
#CPU=68030

PROGRAM=kemojo_tsr
BINARY=$(PROGRAM).bin
SOURCES=kmain.c ikbd_tsr_resident.S

ifndef ROSCO_M68K_DIR
$(info NOTE: ROSCO_M68K_DIR not set, using libs: $(ROSCO_M68K_DEFAULT_DIR)/code/software/libs)
ROSCO_M68K_DIR=$(ROSCO_M68K_DEFAULT_DIR)
else
$(info NOTE: Using ROSCO_M68K_DIR libs in: $(ROSCO_M68K_DIR))
endif

-include $(ROSCO_M68K_DIR)/code/software/software.mk

EXTRA_LIBS=-lsdfat


SERIAL = /dev/tty.usbserial-2130
BAUD   = 115200

.PHONY: upload sd-upload term

# Transfer straight to RAM (0x80000) via ROM bootloader and run immediately
upload: $(BINARY)
	kermit -i -l $(SERIAL) -b $(BAUD) -s $(BINARY)

# Save to SD card via roscoOS shell without running
sd-upload: $(BINARY)
	kermit -l $(SERIAL) -b $(BAUD) \
		-C "output kermit $(BINARY)\13" \
		-C "pause 1" \
		-i -s $(BINARY) \
		-c

term:
	kermit -l $(SERIAL) -b $(BAUD) -c
