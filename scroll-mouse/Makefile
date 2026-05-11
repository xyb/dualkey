FQBN ?= m5stack:esp32:m5stack_chain_dualkey
PORT ?= /dev/cu.usbmodem1101
SKETCH ?= scroll-mouse.ino

.PHONY: build upload monitor

build:
	arduino-cli compile --fqbn $(FQBN) "$(SKETCH)"

upload:
	arduino-cli upload --fqbn $(FQBN) -p "$(PORT)" "$(SKETCH)"

monitor:
	arduino-cli monitor -p "$(PORT)" --config baudrate=115200
