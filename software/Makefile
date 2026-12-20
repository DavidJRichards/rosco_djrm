SUBDIRS = kemojo_ikbd libikbd_mouse mouse_demo memmon xclock tetris sound_test kaleido flash_memmon
DIST_DIR = dist
SD_DIR   = $(DIST_DIR)/sdcard
STAMP   := $(shell date +%Y%m%d-%H%M)

all: tsr lib apps

tsr:
	$(MAKE) -C kemojo_ikbd
	$(MAKE) -C kemojo_ikbd roscode1.bin

lib:
	$(MAKE) -C libikbd_mouse

apps: lib
	$(MAKE) -C mouse_demo
	$(MAKE) -C memmon
	$(MAKE) -C memmon rom
	$(MAKE) -C xclock
	$(MAKE) -C tetris
	$(MAKE) -C sound_test
	$(MAKE) -C kaleido
	$(MAKE) -C flash_memmon

release: all
	rm -rf $(SD_DIR)
	mkdir -p $(SD_DIR)
	cp -f kemojo_ikbd/roscode1.bin       $(SD_DIR)/ROSCODE1.BIN
	cp -f memmon/memmon.bin             $(SD_DIR)/MEMMON.BIN
	cp -f memmon/memmon_rom.bin         $(SD_DIR)/MEMMON_R.BIN
	cp -f flash_memmon/flash_memmon.bin $(SD_DIR)/FLASHMEM.BIN
	cp -f mouse_demo/mouse_demo.bin     $(SD_DIR)/MOUSEDEM.BIN
	cp -f tetris/tetris.bin             $(SD_DIR)/TETRIS.BIN
	cp -f sound_test/sound_test.bin     $(SD_DIR)/SNDTEST.BIN
	cp -f kaleido/kaleido.bin           $(SD_DIR)/KALEIDO.BIN
	cp -f xclock/xclock.bin             $(SD_DIR)/XCLOCK.BIN
	cd $(SD_DIR) && zip -q ../rosco-djrm-$(STAMP).zip *.BIN
	@echo "Created SD card image in $(SD_DIR)/ and archive $(DIST_DIR)/rosco-djrm-$(STAMP).zip"

clean:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done
	rm -rf $(DIST_DIR)

.PHONY: all tsr lib apps release clean
