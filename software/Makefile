SUBDIRS = kemojo_ikbd libikbd_mouse mouse_demo memmon xclock tetris sound_test kaleido

all: tsr lib apps

tsr:
	$(MAKE) -C kemojo_ikbd

lib:
	$(MAKE) -C libikbd_mouse

apps: lib
	$(MAKE) -C mouse_demo
	$(MAKE) -C memmon
	$(MAKE) -C xclock
	$(MAKE) -C tetris
	$(MAKE) -C sound_test
	$(MAKE) -C kaleido

clean:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done

.PHONY: all tsr lib apps clean
