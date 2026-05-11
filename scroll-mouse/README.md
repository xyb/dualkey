# scroll-mouse

BLE HID scroll mouse firmware for Chain DualKey + Chain Encoder.

## Behavior

- Chain Encoder rotation sends BLE mouse wheel events.
- KEY2 scrolls up.
- KEY1 scrolls down.
- Holding KEY1 / KEY2 repeats scroll after 400 ms, then every 50 ms.
- Encoder center single click toggles scroll direction.
- Encoder center double click resets scroll direction.
- Encoder center long press rescans the Chain bus.
- BLE name is `ChainScroll-XXXX`, where `XXXX` is the BLE MAC suffix.

## Build

```bash
make build
make upload PORT=/dev/cu.usbmodem1101
make monitor PORT=/dev/cu.usbmodem1101
```

From the repository root:

```bash
make build-scroll
make flash-scroll PORT=/dev/cu.usbmodem1101
make monitor-scroll PORT=/dev/cu.usbmodem1101
```

## Debugging

Serial status prints every 5 seconds:

```text
[STATUS] ble=connected switch=BLE right=none left=encoder reverse=false dbg_batt=100 vbat=3.84 vbus=4.98 chg=1.61
```

Temporary BLE Battery Level status codes:

| Code | Meaning |
| --- | --- |
| 100 | At least one Chain bus detects the Encoder. |
| 91 | Neither Chain bus detects the Encoder. |
| 80 | Repeated Encoder read failures occurred. |

The firmware also stores a short blackbox log in NVS. It is printed at boot as:

```text
[BLACKBOX] recent events:
```

See `../docs/troubleshooting.md` for the current battery-mode Encoder issue.
