# Machine-specific serial port settings (override in local_serial.mk or via environment)
PORT       ?= /dev/cu.usbserial-2130
BAUD       := 115200
SEND_CMD   ?= ../tools/send_serial_cmd.py
DEPLOY_BIN ?= $(PROGRAM).bin

# Allow machine-specific overrides in local_serial.mk
-include $(dir $(lastword $(MAKEFILE_LIST)))local_serial.mk

.PHONY: sd rxg go upload term xtui_get

xtui_get: $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "g" 0.2
	@sleep 0.3
	kermit -i -l $(PORT) -b $(BAUD) -C "set carrier-watch off, set flow none, set send packet-length 4095, set file names literal, send $(DEPLOY_BIN), exit"

xtui_put:
	kermit -i -l $(PORT) -b $(BAUD) -C "set carrier-watch off, set flow none, set file collision overwrite, receive, exit"

xtui_get_: $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "g" 0.2
	@sleep 0.3
	kermit -l $(PORT) -b $(BAUD) -s $(DEPLOY_BIN)

sd: $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "rxs" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(DEPLOY_BIN)

rxg: $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "rxg" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(DEPLOY_BIN)

go: $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "rx" 5
	@sleep 0.4
	kermit -i -l $(PORT) -b $(BAUD) -s $(DEPLOY_BIN)
	python3 $(SEND_CMD) $(PORT) "go" 5

upload: $(DEPLOY_BIN)
	kermit -l $(PORT) -b $(BAUD) -s $(DEPLOY_BIN)

term:
	kermit -i -l $(PORT) -b $(BAUD) -c
