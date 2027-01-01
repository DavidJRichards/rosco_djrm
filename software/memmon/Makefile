# Make Hardware Monitor for rosco_m68k Pro (68030)
#
# Copyright (c) 2020-2022 Ross Bamford and contributors
# See LICENSE

ROSCO_M68K_DEFAULT_DIR=../../..
CPU=68030
PROGRAM=memmon

KERM_INC = $(ROSCO_M68K_DIR)/code/firmware/rosco_m68k_firmware/stage2/kermit/include
XOSERA_DIR = $(HOME)/Documents/GitHub/Xosera/xosera_m68k_api

ifndef ROSCO_M68K_DIR
$(info NOTE: ROSCO_M68K_DIR not set, using libs: $(ROSCO_M68K_DEFAULT_DIR)/code/software/libs)
ROSCO_M68K_DIR=$(ROSCO_M68K_DEFAULT_DIR)
else
$(info NOTE: Using ROSCO_M68K_DIR libs in: $(ROSCO_M68K_DIR))
endif

-include $(ROSCO_M68K_DIR)/code/software/software.mk
LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

EXTRA_CFLAGS=--param=min-pagesize=0 -O1 -fsigned-char -Wno-missing-field-initializers -Wno-pedantic -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough
EXTRA_CFLAGS += -I. -I../common/mon -I$(KERM_INC) -DNODEBUG -DRECVONLY -DNO_CTRLC -DSTATIC=static \
                -D"debug(...)=((void)0)" -DDB_MSG=0 -DDB_LOG=0 -DDB_CHR=0 -DDB_PKT=0 \
                -Wno-old-style-declaration -Wno-maybe-uninitialized -Wno-unused-variable \
                -Wno-unused-but-set-variable -Wno-stringop-overflow
EXTRA_CFLAGS += -I$(XOSERA_DIR)

# Keep memmon at -O1 for .rodata/ekermit stability, while compiling 1-Wire bit-banging at -O2
rosco_ds18b20.o: EXTRA_CFLAGS += -O2

EXTRA_LIBS=-leasy68k -lsdfat

MON_COMMON_OBJ = ../common/mon/mon_cmd.o
$(MON_COMMON_OBJ): ../common/mon/mon_cmd.c ../common/mon/mon_cmd.h
	$(CC) $(CFLAGS) $(EXTRA_CFLAGS) -c $< -o $@

$(ELF): $(MON_COMMON_OBJ)

ROM_LIB_DIR := $(ROSCO_M68K_DIR)/code/software/libs/build/lib
ROM_LIBS    := $(filter-out -lstart_serial,$(LIBS))
ALL_ROM_OBJS := $(sort rom_start.o $(OBJECTS) $(MON_COMMON_OBJ))

rom_start.o: rom_start.S
	$(AS) $(ASFLAGS) -o $@ $<

memmon_rom.elf: $(ALL_ROM_OBJS) memmon_rom.ld
	$(CC) $(CFLAGS) -nostdlib -L$(ROM_LIB_DIR) -Wl,-T,memmon_rom.ld,-Map=memmon_rom.map,--gc-sections $(ALL_ROM_OBJS) $(ROM_LIBS) -o $@

memmon_rom.bin: memmon_rom.elf
	$(OBJCOPY) -O binary $< $@
	@ls -l $@

.PHONY: rom
rom: memmon_rom.bin

MEMMON_R.BIN: memmon_rom.bin
	cp -f $< $@

.PHONY: romsd
romsd: MEMMON_R.BIN
	$(MAKE) sd DEPLOY_BIN=MEMMON_R.BIN

include ../common_serial.mk
