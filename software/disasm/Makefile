# Make 68030 Disassembler for rosco_m68k Classic v2
#

ROSCO_M68K_DEFAULT_DIR=../../..
CPU=68030
PROGRAM=disasm
OBJECTS=disasm.o

ifndef ROSCO_M68K_DIR
$(info NOTE: ROSCO_M68K_DIR not set, using libs: $(ROSCO_M68K_DEFAULT_DIR)/code/software/libs)
ROSCO_M68K_DIR=$(ROSCO_M68K_DEFAULT_DIR)
else
$(info NOTE: Using ROSCO_M68K_DIR libs in: $(ROSCO_M68K_DIR))
endif

-include $(ROSCO_M68K_DIR)/code/software/software.mk
LDSCRIPT=$(ROSCO_M68K_DIR)/code/software/libs/build/lib/ld/serial/hugerom_rosco_m68k_program.ld

EXTRA_CFLAGS=--param=min-pagesize=0 -O1 -fsigned-char -Wno-missing-field-initializers -Wno-pedantic -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough
EXTRA_LIBS=-leasy68k -lprintf

SERIAL = /dev/tty.usbserial-2130
BAUD   = 115200

.PHONY: upload sd-upload term

# Transfer straight to RAM via ROM bootloader and run immediately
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
