PROGRAM=xview
SOURCES=xview.c
EXTRA_LIBS=-lsdfat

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
		-i -s $(BINARY) 

term:
	kermit -l $(SERIAL) -b $(BAUD) -c


SD_NAME ?= $(shell echo $(PROGRAM).BIN | tr a-z A-Z)
STAGING ?= 0x00080000
SERIAL  ?= /dev/tty.usbserial-2130
BAUD    ?= 115200

sd: $(BINARY)
	@SIZE=$$(wc -c < $(BINARY) | tr -d ' '); \
	HEXSIZE=$$(printf '%X' $$SIZE); \
	echo "Uploading $(BINARY) ($$SIZE / 0x$$HEXSIZE bytes) -> SD:/$(SD_NAME)..."; \
	kermit -l $(SERIAL) -b $(BAUD) \
		-C "output \13" \
		-C "pause 1" \
		-C "output rx $(STAGING)\13" \
		-C "pause 1" \
		-i -s $(BINARY); \
	kermit -l $(SERIAL) -b $(BAUD) \
		-C "output save $(SD_NAME) $(STAGING) +0x$$HEXSIZE\13" \
		-C "pause 1" \
		-C "quit"
