CPU=68030
PROGRAM=xview
SOURCES=xview.c xra_view.c rosco_args.c
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=-DFATFS_INC_TIME_DATE_SUPPORT=1 --param=min-pagesize=0 -Wno-array-bounds

include $(XOSERA_M68K_API)/common_xosera_m68k.mk
include ../common_serial.mk
