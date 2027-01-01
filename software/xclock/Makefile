CPU=68030
PROGRAM=xclock
SOURCES=main.c xclock_gfx.c xclock_log.c rosco_i2c.c rosco_rtc_ee.c rosco_ds18b20.c rosco_log.c rosco_parallel.c rosco_delay.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld
include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk