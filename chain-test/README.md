# chain-test — DualKey + Chain Encoder 硬件验证

用 Arduino + M5Chain 库验证 Chain DualKey + Chain Encoder 硬件工作正常，不发 BLE。

## 功能

- 扫描 DualKey 左右两个 Grove 口上的 Chain 设备
- 读 Encoder 旋转位置 + 增量 + 按键（单击/双击/长按）
- 读 DualKey 自身两个机械键（GPIO 17 左 / GPIO 0 右）
- 全部通过 USB Serial @ 115200 打印

## 引脚

| | GPIO |
|---|---|
| 左键 | 17 (active low) |
| 右键 | 0 (active low，同时是 BOOT) |
| 右侧 Grove TX/RX (UART1) | 48 / 47 |
| 左侧 Grove TX/RX (UART2) | 6 / 5 |

## 用法

```
make build    # 编译
make flash    # 编译+烧录（PORT 默认 /dev/cu.usbmodem1101）
make monitor  # 串口输出
```

覆盖工厂固件。要恢复得重新烧 M5Stack 官方 bin。

## 依赖

- arduino-cli
- `m5stack:esp32` 核心
- `M5Chain` Arduino 库（`arduino-cli lib install "M5Chain@1.0.3"`）
- FQBN: `m5stack:esp32:m5stack_chain_dualkey`
