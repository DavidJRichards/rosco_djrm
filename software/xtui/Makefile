CPU=68030
PROGRAM=xtui
KERM_DIR=../common/ekermit
MON_DIR=../common/mon
MEMMON_DIR=../memmon
HW_DIR=../rosco_hw

SOURCES=main.c xtui.c xedit_core.c sd_part.c rosco_args.c xra_view.c forth_scr_edit.c \
        xtui_kermit.c w5500_spi.c w5500_tcp.c $(KERM_DIR)/kermit.c \
        $(MON_DIR)/mon_cmd.c \
        $(HW_DIR)/rosco_i2c.c $(HW_DIR)/rosco_rtc_ee.c $(HW_DIR)/rosco_time.c \
        $(HW_DIR)/rosco_delay.c \
        $(MEMMON_DIR)/asm.c $(MEMMON_DIR)/boot_nvram.c $(MEMMON_DIR)/bus.c \
        $(MEMMON_DIR)/debug.c $(MEMMON_DIR)/disasm.c $(MEMMON_DIR)/i2c.c \
        $(MEMMON_DIR)/irq.c $(MEMMON_DIR)/logger.c $(MEMMON_DIR)/partest.c \
        $(MEMMON_DIR)/rosco_ds18b20.c $(MEMMON_DIR)/rosco_io_irq.c \
        $(MEMMON_DIR)/rosco_log.c $(MEMMON_DIR)/rosco_parallel.c \
        $(MEMMON_DIR)/sdload.c $(MEMMON_DIR)/serial_con.c $(MEMMON_DIR)/symbols.c \
        $(MEMMON_DIR)/term.c $(MEMMON_DIR)/vidmode.c \
        exec_hook.S

EXTRA_CFLAGS=-I$(KERM_DIR)/include -I$(MON_DIR) -I$(MEMMON_DIR) -I$(HW_DIR) \
             -include stdbool.h -DFATFS_INC_TIME_DATE_SUPPORT=1 \
             -DNODEBUG -DNO_CTRLC -DSTATIC=static -DP_WSLOTS=2 \
             -D"debug(...)=((void)0)" -DDB_MSG=0 -DDB_LOG=0 -DDB_CHR=0 -DDB_PKT=0 \
             -fsigned-char --param=min-pagesize=0 -Wno-array-bounds \
             -Wno-old-style-declaration -Wno-unused-parameter -Wno-sign-compare \
             -Wno-implicit-fallthrough -Wno-maybe-uninitialized -Wno-unused-variable \
             -Wno-unused-but-set-variable -Wno-stringop-overflow -Wno-pedantic \
             -Wno-missing-field-initializers

EXTRA_LIBS=-leasy68k -lsdfat
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

$(KERM_DIR)/kermit.o: EXTRA_CFLAGS += -O1
xtui_kermit.o: EXTRA_CFLAGS += -O1
$(MEMMON_DIR)/rosco_ds18b20.o: EXTRA_CFLAGS += -O2
include $(XOSERA_M68K_API)/common_xosera_m68k.mk

ROM_LIB_DIR  := $(ROSCO_M68K_DIR)/code/software/libs/build/lib
ROM_LIBS     := $(filter-out -lstart_serial,$(LIBS))
ALL_ROM_OBJS := $(sort rom_start.o $(OBJECTS))

rom_start.o: rom_start.S mem_map.h
	$(CC) -c -mcpu=68030 -march=68030 -I. -o $@ $<

xtui_rom.elf: $(ALL_ROM_OBJS) xtui_rom.ld
	$(CC) $(CFLAGS) -nostdlib -L$(ROM_LIB_DIR) -L$(XOSERA_M68K_API) \
	      -Wl,-T,xtui_rom.ld,-Map=xtui_rom.map,--gc-sections $(ALL_ROM_OBJS) $(ROM_LIBS) -o $@

xtui_rom.bin: xtui_rom.elf
	$(OBJCOPY) -O binary $< $@
	@ls -l $@

XTUI_R.BIN: xtui_rom.bin
	cp -f $< $@

.PHONY: rom
rom: xtui_rom.bin XTUI_R.BIN

include ../common_serial.mk
