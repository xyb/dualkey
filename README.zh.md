<sub><a href="README.md">🌐 English</a> · <b>中文</b></sub>

# dualkey

M5Stack Chain DualKey 和 Chain Encoder 的固件实验项目。

主要目标是做一个小型 BLE 滚动控制器：旋转 Chain Encoder 发送 BLE 鼠标滚轮事件，两个 DualKey 按键提供手动上下滚动快捷键。

## 硬件

- M5Stack Chain DualKey (C147)
- M5Stack Chain Encoder (U207)
- Chain Bridge / HY2.0-4P 连接线

Encoder 通常接在左侧 Chain 口：

| 接口 | 信号 | GPIO |
| --- | --- | --- |
| Left Chain | TX / RX | 6 / 5 |
| Right Chain | TX / RX | 48 / 47 |
| KEY1 | 输入，低电平触发 | 0 |
| KEY2 | 输入，低电平触发 | 17 |
| Switch BLE / Wi-Fi | 输入 | 8 / 7 |
| Battery / USB ADC | 输入 | 10 / 2 |

引脚说明和电源排查记录见 `docs/hardware.md`。

## 项目结构

| 路径 | 用途 |
| --- | --- |
| `chain-test/` | 硬件验证草图，带串口输出和 LED 反馈。 |
| `chain-test/minimal-test/` | 最小化 USB CDC 和按键功能测试。 |
| `scroll-mouse/` | BLE HID 滚动鼠标固件。 |

## 前置依赖

安装 Arduino CLI、M5Stack ESP32 板支持包和依赖库：

```bash
arduino-cli core install m5stack:esp32
arduino-cli lib install "M5Chain"
arduino-cli lib install "ESP32 BLE Keyboard"
arduino-cli lib install "Adafruit NeoPixel"
```

本地使用的 `ESP32 BLE Keyboard` 通过已有的 `sendMouseScroll()` 补丁支持鼠标滚轮，该补丁来自 Cardputer BLE 键盘项目。

## 编译与烧录

默认串口为 `/dev/cu.usbmodem1101`。

```bash
make build-scroll
make flash-scroll PORT=/dev/cu.usbmodem1101
make monitor-scroll PORT=/dev/cu.usbmodem1101
```

硬件测试草图：

```bash
make build-chain-test
make flash-chain-test PORT=/dev/cu.usbmodem1101
make monitor-chain-test PORT=/dev/cu.usbmodem1101
```

## 当前状态

`scroll-mouse/` 在 USB 供电时正常工作：

- BLE 名称为 `ChainScroll-XXXX`，后缀取自 BLE MAC 地址。
- 旋转 Encoder 发送鼠标滚轮事件。
- KEY2 向上滚动，KEY1 向下滚动。
- 长按 KEY1 / KEY2 持续重复滚动事件。
- 按下 Encoder 中键切换滚动方向。

已知问题：拔掉 USB、切换到电池模式在 BLE 开关位置运行时，KEY1 / KEY2 通过 BLE 仍然有效，但 Chain Encoder 的旋转无法被检测到。黑盒日志显示，拔掉 USB 后 Chain 总线扫描不到任何设备，重新插上 USB 后又能检测到 Encoder。

排查记录和下一步检查方向见 `docs/troubleshooting.md`。

## 仓库规范

Arduino 编译产物已加入 `.gitignore`。源文件、Makefile 和文档应提交到仓库。除非有明确的发布流程，不要提交本地编译目录或生成的固件二进制文件。
