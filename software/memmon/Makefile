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
#EXTRA_CFLAGS=-O2 -fsigned-char -Wno-missing-field-initializers -Wno-pedantic -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough
EXTRA_CFLAGS=-O1 -fsigned-char -Wno-missing-field-initializers -Wno-pedantic -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough


EXTRA_CFLAGS += -I$(KERM_INC) -DNODEBUG -DRECVONLY -DNO_CTRLC -DSTATIC=static \
                -D"debug(...)=((void)0)" -DDB_MSG=0 -DDB_LOG=0 -DDB_CHR=0 -DDB_PKT=0 \
                -Wno-old-style-declaration -Wno-maybe-uninitialized -Wno-unused-variable \
                -Wno-unused-but-set-variable -Wno-stringop-overflow

EXTRA_CFLAGS += -I$(XOSERA_DIR)

# Keep memmon at -O1 for .rodata/ekermit stability, while compiling 1-Wire bit-banging at -O2
rosco_ds18b20.o: EXTRA_CFLAGS += -O2


EXTRA_LIBS=-leasy68k -lsdfat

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
