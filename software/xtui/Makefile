CPU=68030
PROGRAM=xtui
KERM_DIR=../common/ekermit
HW_DIR=../rosco_hw
SOURCES=main.c xtui.c xtui_edit.c xtui_kermit.c $(KERM_DIR)/kermit.c \
        $(HW_DIR)/rosco_i2c.c $(HW_DIR)/rosco_rtc_ee.c $(HW_DIR)/rosco_time.c \
        $(HW_DIR)/rosco_delay.c exec_hook.S
EXTRA_CFLAGS=-I$(KERM_DIR)/include -I$(HW_DIR) -include stdbool.h -DFATFS_INC_TIME_DATE_SUPPORT=1 \
             -DNODEBUG -DNO_CTRLC -DSTATIC=static \
             -D"debug(...)=((void)0)" -DDB_MSG=0 -DDB_LOG=0 -DDB_CHR=0 -DDB_PKT=0 \
             -fsigned-char --param=min-pagesize=0 -Wno-array-bounds \
             -Wno-old-style-declaration -Wno-unused-parameter -Wno-sign-compare \
             -Wno-implicit-fallthrough -Wno-maybe-uninitialized -Wno-unused-variable \
             -Wno-unused-but-set-variable -Wno-stringop-overflow -Wno-pedantic
EXTRA_LIBS=-lsdfat
SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

$(KERM_DIR)/kermit.o: EXTRA_CFLAGS += -O1
xtui_kermit.o: EXTRA_CFLAGS += -O1

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk
