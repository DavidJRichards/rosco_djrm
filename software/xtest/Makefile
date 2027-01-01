CPU=68000
PROGRAM=kemojo_ikbd
SOURCES=kmain.c ikbd_tsr_resident.S
EXTRA_LIBS=-lsdfat
EXTRA_CFLAGS+=--param=min-pagesize=0 -Wno-array-bounds

SERIAL_LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld
include $(XOSERA_M68K_API)/common_xosera_m68k.mk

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
