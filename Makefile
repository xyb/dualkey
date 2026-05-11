PORT ?= /dev/cu.usbmodem1101

.PHONY: help build-scroll flash-scroll monitor-scroll build-chain-test flash-chain-test monitor-chain-test clean

help:
	@echo "Targets:"
	@echo "  build-scroll        Compile BLE scroll mouse firmware"
	@echo "  flash-scroll        Upload BLE scroll mouse firmware"
	@echo "  monitor-scroll      Open serial monitor for scroll firmware"
	@echo "  build-chain-test    Compile hardware test sketch"
	@echo "  flash-chain-test    Upload hardware test sketch"
	@echo "  monitor-chain-test  Open serial monitor for hardware test"
	@echo "  clean               Remove Arduino build directories"

build-scroll:
	$(MAKE) -C scroll-mouse build PORT="$(PORT)"

flash-scroll:
	$(MAKE) -C scroll-mouse upload PORT="$(PORT)"

monitor-scroll:
	$(MAKE) -C scroll-mouse monitor PORT="$(PORT)"

build-chain-test:
	$(MAKE) -C chain-test build PORT="$(PORT)"

flash-chain-test:
	$(MAKE) -C chain-test flash PORT="$(PORT)"

monitor-chain-test:
	$(MAKE) -C chain-test monitor PORT="$(PORT)"

clean:
	$(MAKE) -C chain-test clean
	rm -rf scroll-mouse/build
