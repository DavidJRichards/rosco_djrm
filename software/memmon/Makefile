# Make Hardware Monitor for rosco_m68k Pro (68030)
#
# Copyright (c) 2020-2022 Ross Bamford and contributors
# See LICENSE

ROSCO_M68K_DEFAULT_DIR=../../..
CPU=68030
PROGRAM=memmon

KERM_INC = $(ROSCO_M68K_DIR)/code/firmware/rosco_m68k_firmware/stage2/kermit/include

#XOSERA_DIR = $(ROSCO_M68K_DIR)/code/firmware/rosco_m68k_firmware/stage1/videoXoseraANSI

XOSERA_DIR = $(HOME)/Documents/GitHub/Xosera/xosera_m68k_api
#EXTRA_CFLAGS += -I$(XOSERA_DIR)


ifndef ROSCO_M68K_DIR
$(info NOTE: ROSCO_M68K_DIR not set, using libs: $(ROSCO_M68K_DEFAULT_DIR)/code/software/libs)
ROSCO_M68K_DIR=$(ROSCO_M68K_DEFAULT_DIR)
else
$(info NOTE: Using ROSCO_M68K_DIR libs in: $(ROSCO_M68K_DIR))
endif

-include $(ROSCO_M68K_DIR)/code/software/software.mk
EXTRA_CFLAGS=-O1 -fsigned-char -Wno-missing-field-initializers -Wno-pedantic -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough

EXTRA_CFLAGS += -I$(KERM_INC) -DNODEBUG -DRECVONLY -DNO_CTRLC -DSTATIC=static \
                -D"debug(...)=((void)0)" -DDB_MSG=0 -DDB_LOG=0 -DDB_CHR=0 -DDB_PKT=0 \
                -Wno-old-style-declaration -Wno-maybe-uninitialized -Wno-unused-variable \
                -Wno-unused-but-set-variable -Wno-stringop-overflow

EXTRA_CFLAGS += -I$(XOSERA_DIR)

EXTRA_LIBS=-leasy68k -lsdfat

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
		-i -s $(BINARY) 

term:
	kermit -l $(SERIAL) -b $(BAUD) -c
