SUBDIRS = kemojo_ikbd libikbd_mouse mouse_demo

all: tsr lib demo

tsr:
	$(MAKE) -C kemojo_ikbd

lib:
	$(MAKE) -C libikbd_mouse

demo: lib
	$(MAKE) -C mouse_demo

clean:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done

.PHONY: all tsr lib demo clean