# Troubleshooting

## Encoder Works On USB But Not On Battery

### Symptom

With USB connected, `scroll-mouse/` detects the Chain Encoder and rotation sends
BLE mouse wheel events. After unplugging USB and switching to the BLE side,
KEY1 / KEY2 still scroll over BLE, but Encoder rotation has no effect.

### What This Rules Out

- BLE HID connection is not the primary problem, because KEY1 / KEY2 still send
  scroll events.
- macOS scroll handling is not the primary problem, because USB-powered Encoder
  scroll works.
- LED behavior is not usable evidence in the current firmware. The scroll
  firmware does not provide a reliable LED status indicator.

### Blackbox Logging

`scroll-mouse/` writes recent key events to ESP32 NVS through `Preferences`.
This allows checking what happened while the device was running only on battery.

Events currently recorded:

- `boot`
- `scan-none`
- `scan-empty`
- `encoder`
- `read-fail`

To read the log:

```bash
cd ~/projects/dualkey
make monitor-scroll PORT=/dev/cu.usbmodem1101
```

If startup output was missed, reset and capture serial output again.

### Captured Evidence

After reproducing the battery-mode failure and plugging USB back in while the
switch stayed in the BLE position, the blackbox log showed:

```text
scan-none RIGHT sw=BLE vb=3.78 vu=0.48
scan-none LEFT  sw=BLE vb=3.77 vu=0.48
scan-none RIGHT sw=BLE vb=3.77 vu=0.50
scan-none LEFT  sw=BLE vb=3.77 vu=0.50
encoder   LEFT id=1 sw=BLE vb=3.82 vu=4.98
```

Interpretation:

- Battery + BLE switch position: both Chain buses scanned no devices.
- After USB was plugged in: the left Chain bus detected the Encoder again.

### Current Hypotheses

1. Chain port `VOUT` is missing or low in battery mode.
2. Encoder starts unreliably from battery mode because of voltage dip or inrush.
3. Arduino firmware misses a board support initialization step that the factory
   firmware performs.

### Next Checks

1. Measure `VOUT` to `GND` on the Chain connector in battery + BLE mode.
2. Test official factory firmware in battery + BLE mode.
3. If official firmware works, compare its board support code with this Arduino
   sketch, especially power, switch, ADC, and Chain bus initialization.

## USB Upload Fails Or Hangs

If upload fails after switching power modes, unplug and replug USB, then confirm
the serial port:

```bash
arduino-cli board list
```

Expected port during development:

```text
/dev/cu.usbmodem1101
```

Then build and upload separately:

```bash
make build-scroll
make flash-scroll PORT=/dev/cu.usbmodem1101
```

This separates compile errors from USB serial connection issues.
