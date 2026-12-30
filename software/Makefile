SUBDIRS = kemojo_ikbd libikbd_mouse mouse_demo memmon xclock tetris sound_test kaleido flash_memmon xtui sdtest xview xedit figforth xkermit kermit_cli x3d exptest disasm mmu_explore
DIST_DIR = dist
SD_DIR   = $(DIST_DIR)/sdcard
STAMP   := $(shell date +%Y%m%d-%H%M)
TAG     := release-$(STAMP)

all: tsr lib apps

tsr:
	$(MAKE) -C kemojo_ikbd
	$(MAKE) -C kemojo_ikbd roscode1.bin

lib:
	$(MAKE) -C libikbd_mouse

apps: lib
	$(MAKE) -C memmon all rom
	$(MAKE) -C xtui all rom
	$(MAKE) -C xedit
	$(MAKE) -C figforth
	$(MAKE) -C flash_memmon
	$(MAKE) -C kemojo_ikbd
	$(MAKE) -C xview
	$(MAKE) -C xclock
	$(MAKE) -C x3d
	$(MAKE) -C exptest
	$(MAKE) -C disasm
	$(MAKE) -C mmu_explore
	$(MAKE) -C sdtest
	$(MAKE) -C sound_test
	$(MAKE) -C mouse_demo
	$(MAKE) -C tetris
	$(MAKE) -C kaleido
	$(MAKE) -C xkermit
	$(MAKE) -C kermit_cli
	
stage: all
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
	cp -f kaleido/FLAMM.XRA             $(SD_DIR)/FLAMM.XRA
	cp -f xclock/xclock.bin             $(SD_DIR)/XCLOCK.BIN
	cp -f xtui/xtui.bin                 $(SD_DIR)/XTUI.BIN
	cp -f xtui/xtui_rom.bin             $(SD_DIR)/XTUI_R.BIN
	cp -f sdtest/sdtest.bin             $(SD_DIR)/SDTEST.BIN
	cp -f xview/xview.bin               $(SD_DIR)/XVIEW.BIN
	cp -f xedit/xedit.bin               $(SD_DIR)/XEDIT.BIN
	cp -f figforth/figforth.bin         $(SD_DIR)/FIGFORTH.BIN
	cp -f x3d/x3d.bin                   $(SD_DIR)/X3D.BIN
	cp -f exptest/exptest.bin           $(SD_DIR)/EXPTEST.BIN
	cp -f disasm/disasm.bin             $(SD_DIR)/DISASM.BIN
	cp -f mmu_explore/mmu_explore.bin   $(SD_DIR)/MMUEXP.BIN
	cp -f xkermit/xkermit.bin           $(SD_DIR)/XKERMIT.BIN
	cp -f kermit_cli/kermit_cli.bin     $(SD_DIR)/KCLI.BIN
	
	@echo "Staged SD card files in $(SD_DIR)/"

release: all
	@if [ -n "$$(git status --porcelain --untracked-files=no)" ]; then \
		echo "ERROR: Uncommitted changes detected. Commit your changes before running 'make release'."; \
		exit 1; \
	fi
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
	cp -f kaleido/FLAMM.XRA             $(SD_DIR)/FLAMM.XRA
	cp -f xclock/xclock.bin             $(SD_DIR)/XCLOCK.BIN
	cp -f xtui/xtui.bin                 $(SD_DIR)/XTUI.BIN
	cp -f xtui/xtui_rom.bin             $(SD_DIR)/XTUI_R.BIN
	cp -f sdtest/sdtest.bin             $(SD_DIR)/SDTEST.BIN
	cp -f xview/xview.bin               $(SD_DIR)/XVIEW.BIN
	cp -f xedit/xedit.bin               $(SD_DIR)/XEDIT.BIN
	cp -f figforth/figforth.bin         $(SD_DIR)/FIGFORTH.BIN
	cp -f x3d/x3d.bin                   $(SD_DIR)/X3D.BIN
	cp -f exptest/exptest.bin           $(SD_DIR)/EXPTEST.BIN
	cp -f disasm/disasm.bin             $(SD_DIR)/DISASM.BIN
	cp -f mmu_explore/mmu_explore.bin   $(SD_DIR)/MMUEXP.BIN
	cp -f xkermit/xkermit.bin           $(SD_DIR)/XKERMIT.BIN
	cp -f kermit_cli/kermit_cli.bin     $(SD_DIR)/KCLI.BIN
	cd $(SD_DIR) && zip -q ../rosco-djrm-$(STAMP).zip *.BIN *.XRA
	git tag -a "$(TAG)" -m "Release snapshot $(TAG)"
	git push origin HEAD --tags
	@if command -v gh >/dev/null 2>&1; then \
		gh release create "$(TAG)" $(DIST_DIR)/rosco-djrm-$(STAMP).zip $(SD_DIR)/*.BIN $(SD_DIR)/*.XRA \
			--title "Release $(TAG)" \
			--notes "Distribution build and source snapshot from commit $$(git rev-parse --short HEAD)"; \
	fi
	@echo "Created SD card image in $(SD_DIR)/, archive $(DIST_DIR)/rosco-djrm-$(STAMP).zip, and GitHub tag $(TAG)"

dist: release

clean:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done
	rm -rf $(DIST_DIR)

.PHONY: all tsr lib apps stage release dist clean
