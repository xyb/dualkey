/*
 * DualKey + Chain Encoder 硬件验证测试（LED 可视化版）
 *
 * LED 行为（Serial 看不到时也能判断程序是否工作）：
 *   启动：三个灯全灭
 *   KEY1 按下：KEY1 侧 LED 亮红（WS2812 strip index 1）
 *   KEY2 按下：KEY2 侧 LED 亮蓝（WS2812 strip index 0）
 *   Encoder 顺时针：Encoder LED 点亮，全局亮度 +5（上限 100，影响全部三个灯的亮度）
 *   Encoder 逆时针：Encoder LED 点亮，全局亮度 -5（下限 5）
 *   Encoder 中心键单击：Encoder LED 点亮，颜色循环（绿→洋红→青）
 *   所有 LED：最后一次事件后 3 秒自动熄灭（各自独立计时）
 *
 * 引脚：
 *   KEY1（远挂绳孔）  GPIO  0（active low，也是 BOOT）
 *   KEY2（近挂绳孔）  GPIO 17
 *   DualKey WS2812    data GPIO 21, power GPIO 40
 *   右侧 Grove UART1  TX=48 RX=47
 *   左侧 Grove UART2  TX= 6 RX= 5
 */

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include "M5Chain.h"

constexpr int PIN_KEY1         = 0;
constexpr int PIN_KEY2         = 17;
constexpr int WS2812_PIN       = 21;
constexpr int WS2812_POWER_PIN = 40;
constexpr int NUM_DUALKEY_LEDS = 2;
// WS2812 strip 上 LED 物理顺序与 KEY 顺序相反（实测）
constexpr int LED_IDX_KEY1 = 1;
constexpr int LED_IDX_KEY2 = 0;

constexpr int RIGHT_TXD = 48;
constexpr int RIGHT_RXD = 47;
constexpr int LEFT_TXD  = 6;
constexpr int LEFT_RXD  = 5;

Adafruit_NeoPixel dualkeyLeds(NUM_DUALKEY_LEDS, WS2812_PIN, NEO_GRB + NEO_KHZ800);

Chain chainRight;
Chain chainLeft;

struct BusState {
  Chain      *bus;
  const char *name;
  device_list_t *devices   = nullptr;
  uint8_t     encoder_id   = 0;
  bool        has_encoder  = false;
  int16_t     last_enc_pos = 0;
};

BusState busRight{&chainRight, "RIGHT"};
BusState busLeft{&chainLeft,  "LEFT"};

// Encoder LED 状态
const uint8_t PALETTE[][3] = {
  {0x00, 0xFF, 0x00},  // green
  {0xFF, 0x00, 0xFF},  // magenta
  {0x00, 0xFF, 0xFF},  // cyan
};
constexpr int PALETTE_LEN = sizeof(PALETTE) / sizeof(PALETTE[0]);
int  encColorIdx      = 0;
int  globalBrightness = 50;  // 0-100, 同时作用于三个灯
constexpr unsigned long LED_TIMEOUT_MS = 3000;

// 每个 LED 独立的 "上次活动时间" 和 "当前是否亮着"
unsigned long key1LedActivity = 0;
unsigned long key2LedActivity = 0;
unsigned long encLedActivity  = 0;
bool key1LedOn = false;
bool key2LedOn = false;
bool encLedOn  = false;

// DualKey LED 颜色（setBrightness 按 globalBrightness 缩放）
const uint32_t COL_KEY1_RED  = dualkeyLeds.Color(255, 0, 0);
const uint32_t COL_KEY2_BLUE = dualkeyLeds.Color(0, 80, 255);
const uint32_t COL_OFF       = 0;

bool key1Prev = false;
bool key2Prev = false;

static void setEncoderLed(BusState &bs) {
  if (!bs.has_encoder) return;
  uint8_t op = 0;
  bs.bus->setRGBLight(bs.encoder_id, globalBrightness, &op);
  uint8_t rgb[3] = {PALETTE[encColorIdx][0], PALETTE[encColorIdx][1], PALETTE[encColorIdx][2]};
  bs.bus->setRGBValue(bs.encoder_id, 0, 1, rgb, 3, &op);
  encLedActivity = millis();
  encLedOn       = true;
}

static void clearEncoderLed(BusState &bs) {
  if (!bs.has_encoder) return;
  uint8_t op = 0;
  bs.bus->setRGBLight(bs.encoder_id, 0, &op);
}

// 把 globalBrightness (0-100) 映射到 NeoPixel (0-255)
static void applyDualKeyBrightness() {
  dualkeyLeds.setBrightness((uint8_t)(globalBrightness * 255 / 100));
  dualkeyLeds.show();
}

static void scanBus(BusState &bs) {
  Serial.printf("[%s] scanning...\n", bs.name);
  if (!bs.bus->isDeviceConnected()) {
    Serial.printf("[%s] no device\n", bs.name);
    return;
  }
  uint16_t n = 0;
  if (bs.bus->getDeviceNum(&n) != CHAIN_OK || n == 0) {
    Serial.printf("[%s] no devices\n", bs.name);
    return;
  }
  bs.devices = (device_list_t *)malloc(sizeof(device_list_t));
  bs.devices->count   = n;
  bs.devices->devices = (device_info_t *)malloc(sizeof(device_info_t) * n);
  if (!bs.bus->getDeviceList(bs.devices)) {
    free(bs.devices->devices); free(bs.devices); bs.devices = nullptr;
    return;
  }
  Serial.printf("[%s] %u device(s)\n", bs.name, n);
  for (uint8_t i = 0; i < n; i++) {
    Serial.printf("  id=%u type=0x%02X\n", bs.devices->devices[i].id, bs.devices->devices[i].device_type);
    if (bs.devices->devices[i].device_type == CHAIN_ENCODER_TYPE_CODE) {
      bs.encoder_id  = bs.devices->devices[i].id;
      bs.has_encoder = true;
      uint8_t op = 0;
      bs.bus->setKeyButtonMode(bs.encoder_id, CHAIN_BUTTON_REPORT_MODE, &op);
      clearEncoderLed(bs);  // 启动默认灭
    }
  }
}

static void pollEncoder(BusState &bs) {
  if (!bs.has_encoder) return;
  int16_t inc = 0;
  if (bs.bus->getEncoderIncValue(bs.encoder_id, &inc) == CHAIN_OK && inc != 0) {
    globalBrightness += inc * 5;
    if (globalBrightness > 100) globalBrightness = 100;
    if (globalBrightness < 5)   globalBrightness = 5;
    Serial.printf("[%s] ENC inc=%d brightness=%d\n", bs.name, inc, globalBrightness);
    setEncoderLed(bs);
    applyDualKeyBrightness();
  }
  chain_button_press_type_t pt;
  while (bs.bus->getEncoderButtonPressStatus(bs.encoder_id, &pt)) {
    if (pt == CHAIN_BUTTON_PRESS_SINGLE) {
      encColorIdx = (encColorIdx + 1) % PALETTE_LEN;
      Serial.printf("[%s] ENC center single → color idx=%d\n", bs.name, encColorIdx);
      setEncoderLed(bs);
    } else if (pt == CHAIN_BUTTON_PRESS_DOUBLE) {
      Serial.printf("[%s] ENC center double\n", bs.name);
    } else if (pt == CHAIN_BUTTON_PRESS_LONG) {
      Serial.printf("[%s] ENC center long\n", bs.name);
    }
  }
}

static void pollDualKeyButtons() {
  bool k1 = digitalRead(PIN_KEY1) == LOW;
  bool k2 = digitalRead(PIN_KEY2) == LOW;
  bool needShow = false;

  if (k1 != key1Prev) {
    Serial.printf("[DUALKEY] KEY1 %s\n", k1 ? "DOWN" : "up");
    key1Prev = k1;
  }
  if (k1) {
    if (!key1LedOn) {
      dualkeyLeds.setPixelColor(LED_IDX_KEY1, COL_KEY1_RED);
      key1LedOn = true;
      needShow  = true;
    }
    key1LedActivity = millis();  // 按住期间持续刷新，防止 timeout
  }

  if (k2 != key2Prev) {
    Serial.printf("[DUALKEY] KEY2 %s\n", k2 ? "DOWN" : "up");
    key2Prev = k2;
  }
  if (k2) {
    if (!key2LedOn) {
      dualkeyLeds.setPixelColor(LED_IDX_KEY2, COL_KEY2_BLUE);
      key2LedOn = true;
      needShow  = true;
    }
    key2LedActivity = millis();
  }

  if (needShow) applyDualKeyBrightness();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== DualKey Chain hardware test (LED viz) ===");

  pinMode(PIN_KEY1, INPUT_PULLUP);
  pinMode(PIN_KEY2, INPUT_PULLUP);

  pinMode(WS2812_POWER_PIN, OUTPUT);
  digitalWrite(WS2812_POWER_PIN, LOW);  // active LOW: 拉低才给 WS2812 供电（见工厂固件 esp_duo.c）
  delay(10);
  dualkeyLeds.begin();
  dualkeyLeds.clear();
  applyDualKeyBrightness();  // 三灯启动默认全灭

  chainRight.begin(&Serial1, 115200, RIGHT_RXD, RIGHT_TXD);
  chainLeft.begin (&Serial2, 115200, LEFT_RXD,  LEFT_TXD);
  delay(100);

  scanBus(busRight);
  scanBus(busLeft);

  Serial.println("ready.");
}

static void handleLedTimeouts() {
  unsigned long now = millis();
  bool dualkeyChanged = false;

  if (key1LedOn && now - key1LedActivity > LED_TIMEOUT_MS) {
    dualkeyLeds.setPixelColor(LED_IDX_KEY1, COL_OFF);
    key1LedOn = false;
    dualkeyChanged = true;
  }
  if (key2LedOn && now - key2LedActivity > LED_TIMEOUT_MS) {
    dualkeyLeds.setPixelColor(LED_IDX_KEY2, COL_OFF);
    key2LedOn = false;
    dualkeyChanged = true;
  }
  if (dualkeyChanged) applyDualKeyBrightness();

  if (encLedOn && now - encLedActivity > LED_TIMEOUT_MS) {
    if (busRight.has_encoder) clearEncoderLed(busRight);
    if (busLeft.has_encoder)  clearEncoderLed(busLeft);
    encLedOn = false;
  }
}

void loop() {
  pollDualKeyButtons();
  pollEncoder(busRight);
  pollEncoder(busLeft);
  handleLedTimeouts();
  delay(20);
}
