# Hardware Notes

## Board

M5Stack Chain DualKey (C147) is the host. It contains the ESP32-S3, battery,
two mechanical keys, two WS2812 LEDs, and two Chain expansion ports.

M5Stack Chain Encoder (U207) is the Chain node. It contains an STM32G031, rotary
encoder, center button, and RGB LED.

## Pin Map

| Function | GPIO | Notes |
| --- | --- | --- |
| KEY1 | 0 | Active low; also ESP32 boot strap pin. |
| KEY2 | 17 | Active low. |
| WS2812 data | 21 | DualKey onboard LEDs. |
| WS2812 power | 40 | Official BSP drives this as an open-drain output; `bsp_ws2812_enable(true)` sets the pin low. |
| Switch BLE | 8 | Read as high in one side position. |
| Switch Wi-Fi | 7 | Read as high in the other side position. |
| Battery ADC | 10 | Battery voltage through divider. |
| USB ADC | 2 | VBUS voltage through divider. |
| Charge ADC | 9 | Charge status voltage. |
| Left Chain TX/RX | 6 / 5 | Official examples use `TX=6`, `RX=5`. |
| Right Chain TX/RX | 48 / 47 | Official examples use `TX=48`, `RX=47`. |

## Chain Port Power

Official documentation labels the HY2.0-4P expansion port power pin as
`VOUT 5V` on both sides.

The current blackbox evidence shows this behavior:

- USB connected: left Chain bus detects the Encoder.
- Battery + BLE switch position: both Chain buses report no device.
- USB plugged back in while still in BLE switch position: left Chain bus detects
  the Encoder again.

This narrows the issue to one of these areas:

- Grove / Chain `VOUT` is not at 5V in battery mode.
- Encoder browns out or fails to start when powered from battery mode.
- Arduino firmware is missing a board-level initialization step that the
  factory firmware performs.

## Official Firmware References

The official `M5DualKey-UserDemo` firmware initializes Chain buses with the same
pins used here:

- Left bus: `UART2`, `TX=6`, `RX=5`
- Right bus: `UART1`, `TX=48`, `RX=47`

Its default HID configuration maps Chain Encoder rotation to mouse scroll. This
means wireless-mode Chain Encoder support is expected behavior, not a known
USB-only limitation.

## Next Hardware Checks

1. Measure Chain port `VOUT` to `GND` with a multimeter in battery + BLE switch
   position.
2. Flash the official factory firmware and check whether its web UI detects the
   Encoder while running on battery + BLE switch position.
3. If the factory firmware works on battery, compare its BSP initialization with
   the Arduino sketch.
