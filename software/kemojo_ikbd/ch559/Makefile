PROJECT   = CH559USB
XRAM_SIZE = 0x0800
XRAM_LOC  = 0x0600
CODE_SIZE = 0xEFFF
FREQ_SYS  = 48000000

CC      = sdcc
PACKIHX = packihx
OBJCOPY = objcopy

CFLAGS  = -V -mmcs51 --model-large \
          --xram-size $(XRAM_SIZE) --xram-loc $(XRAM_LOC) \
          --code-size $(CODE_SIZE) -I. -DFREQ_SYS=$(FREQ_SYS)

SRCS = main.c util.c USBHost.c uart.c
RELS = $(SRCS:.c=.rel)

all: $(PROJECT).bin

config.h:
	@echo "// add your personal defines here" > config.h

%.rel: %.c config.h
	$(CC) -c $(CFLAGS) $<

$(PROJECT).ihx: $(RELS)
	$(CC) $(RELS) $(CFLAGS) -o $(PROJECT).ihx

$(PROJECT).hex: $(PROJECT).ihx
	$(PACKIHX) $(PROJECT).ihx > $(PROJECT).hex

$(PROJECT).bin: $(PROJECT).hex
	$(OBJCOPY) -I ihex -O binary $(PROJECT).hex $(PROJECT).bin

flash: $(PROJECT).bin
	ch55xtool -f $(PROJECT).bin

clean:
	rm -f *.asm *.lst *.rel *.rst *.sym *.lk *.map *.mem *.ihx *.hex $(PROJECT).bin

.PHONY: all flash clean

