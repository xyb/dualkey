FQBN      := m5stack:esp32:m5stack_chain_dualkey
SKETCH    := chain-test.ino
BUILD_DIR := build
PORT      ?= /dev/cu.usbmodem1101

.PHONY: help build upload flash monitor clean

help:
	@echo "make build    编译"
	@echo "make upload   上传到 PORT=$(PORT)"
	@echo "make flash    build + upload"
	@echo "make monitor  串口监视（115200）"
	@echo "make clean    清理 build/"

build:
	arduino-cli compile --fqbn $(FQBN) --build-path $(BUILD_DIR) $(SKETCH)

upload:
	arduino-cli upload --fqbn $(FQBN) -p $(PORT) --input-dir $(BUILD_DIR) $(SKETCH)

flash: build upload

monitor:
	arduino-cli monitor -p $(PORT) --config baudrate=115200

clean:
	rm -rf $(BUILD_DIR)
