<sub><b>🌐 English</b> · <a href="README.zh.md">中文</a></sub>

# dualkey

Firmware experiments for the M5Stack Chain DualKey and Chain Encoder.

The main target is a small BLE scroll controller: Chain Encoder rotation sends
BLE mouse wheel events, while the two DualKey buttons provide manual scroll
up/down shortcuts.

## Hardware

- M5Stack Chain DualKey (C147)
- M5Stack Chain Encoder (U207)
- Chain Bridge / HY2.0-4P connector

The Encoder is normally connected to the left Chain port:

| Port | Signal | GPIO |
| --- | --- | --- |
| Left Chain | TX / RX | 6 / 5 |
| Right Chain | TX / RX | 48 / 47 |
| KEY1 | Input, active low | 0 |
| KEY2 | Input, active low | 17 |
| Switch BLE / Wi-Fi | Input | 8 / 7 |
| Battery / USB ADC | Input | 10 / 2 |

See `docs/hardware.md` for pin notes and current power findings.

## Sketches

| Path | Purpose |
| --- | --- |
| `chain-test/` | Hardware validation sketch with serial output and LED feedback. |
| `chain-test/minimal-test/` | Minimal USB CDC and button sanity test. |
| `scroll-mouse/` | BLE HID scroll mouse firmware. |

## Prerequisites

Install Arduino CLI, the M5Stack ESP32 board package, and libraries:

```bash
arduino-cli core install m5stack:esp32
arduino-cli lib install "M5Chain"
arduino-cli lib install "ESP32 BLE Keyboard"
arduino-cli lib install "Adafruit NeoPixel"
```

`ESP32 BLE Keyboard` in this local setup includes mouse wheel support through
the existing `sendMouseScroll()` patch used by the Cardputer BLE keyboard
project.

## Build And Flash

Default serial port is `/dev/cu.usbmodem1101`.

```bash
make build-scroll
make flash-scroll PORT=/dev/cu.usbmodem1101
make monitor-scroll PORT=/dev/cu.usbmodem1101
```

Hardware test sketch:

```bash
make build-chain-test
make flash-chain-test PORT=/dev/cu.usbmodem1101
make monitor-chain-test PORT=/dev/cu.usbmodem1101
```

## Current Status

`scroll-mouse/` works when powered over USB:

- BLE name is `ChainScroll-XXXX`, using the BLE MAC suffix.
- Encoder rotation sends mouse wheel events.
- KEY2 scrolls up, KEY1 scrolls down.
- Holding KEY1 / KEY2 repeats scroll events.
- Encoder center click toggles scroll direction.

Known issue: when the device is unplugged and running from battery in the BLE
switch position, KEY1 / KEY2 still work over BLE, but Chain Encoder rotation is
not detected. Blackbox logs show the Chain bus scans no devices while USB is
absent, then detects the Encoder again after USB is plugged back in.

See `docs/troubleshooting.md` for the captured evidence and next checks.

## Repository Hygiene

Arduino build outputs are ignored. Source files, Makefiles, and documentation
should stay committed. Do not commit local build directories or generated
firmware binaries unless there is a specific release process.
