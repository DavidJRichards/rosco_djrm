PROGRAM=kaleido
SOURCES=main.c kaleido_beads.c kaleido_hud.c
CPU=68030
MOUSE_LIB=../libikbd_mouse
EXTRA_LIBS=$(MOUSE_LIB)/libikbd_mouse.a -lsdfat
EXTRA_CFLAGS+=-I$(MOUSE_LIB)/include --param=min-pagesize=0 -Wno-array-bounds

include $(XOSERA_M68K_API)/common_xosera_m68k.mk

include ../common_serial.mk