CC      = m68k-elf-gcc
AR      = m68k-elf-ar
CPU     ?= 68030

ROSCO_INC = /Users/david/Documents/GitHub/rosco_m68k/code/software/libs/build/include
CFLAGS    = -std=c11 -ffreestanding -nostdlib -O2 -Wall -Wextra --param=min-pagesize=0 \
            -mcpu=$(CPU) -march=$(CPU) -DROSCO_M68K \
            -Iinclude -I$(ROSCO_INC)

TARGET  = libikbd_mouse.a
OBJS    = src/ikbd_mouse.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(AR) rcs $@ $^

src/%.o: src/%.c include/ikbd_mouse.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean
