AS      = m68k-elf-rosco-as
OBJCOPY = m68k-elf-rosco-objcopy

TARGET  = emutos_run.bin
SD_NAME = roscode1.bin

all: $(TARGET) $(SD_NAME)

emutos_run.o: emutos_run.S
	$(AS) -mcpu=68030 emutos_run.S -o emutos_run.o

$(TARGET): emutos_run.o
	$(OBJCOPY) -O binary -j .text emutos_run.o $(TARGET)

$(SD_NAME): $(TARGET)
	cp $(TARGET) $(SD_NAME)

clean:
	rm -f emutos_run.o $(TARGET) $(SD_NAME)
