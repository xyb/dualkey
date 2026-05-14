/*
 * Chain DualKey + Chain Encoder BLE scroll mouse.
 *
 * First usable test firmware:
 * - Chain Encoder rotation -> BLE HID mouse wheel
 * - KEY2 / KEY1 -> manual scroll up / down test buttons
 * - Encoder center single click -> reverse scroll direction
 * - Encoder RGB gives local feedback when rotation is detected
 *
 * Build:
 *   arduino-cli compile --fqbn m5stack:esp32:m5stack_chain_dualkey scroll-mouse.ino
 */

#include <Arduino.h>
#include <BleKeyboard.h>
#include <Preferences.h>
#include <esp_mac.h>
#include "M5Chain.h"

constexpr int PIN_KEY1 = 0;   // farther from lanyard hole, active low
constexpr int PIN_KEY2 = 17;  // closer to lanyard hole, active low
constexpr int PIN_SWITCH_BLE = 8;
constexpr int PIN_SWITCH_WIFI = 7;
constexpr int PIN_ADC_CHRG = 9;
constexpr int PIN_ADC_BATT = 10;
constexpr int PIN_ADC_VBUS = 2;

constexpr int RIGHT_TXD = 48;
constexpr int RIGHT_RXD = 47;
constexpr int LEFT_TXD  = 6;
constexpr int LEFT_RXD  = 5;

constexpr int8_t SCROLL_STEP = 3;
constexpr unsigned long KEY_REPEAT_DELAY_MS = 400;
constexpr unsigned long KEY_REPEAT_RATE_MS = 50;
constexpr unsigned long LED_TIMEOUT_MS = 250;
constexpr unsigned long RESCAN_INTERVAL_MS = 3000;
constexpr unsigned long STATUS_INTERVAL_MS = 5000;
constexpr uint8_t BLACKBOX_SIZE = 24;

// Declared up here so the Arduino IDE's auto-generated function prototypes
// (which it injects at the top of the file before user code) can reference
// these types. Moving the definitions down causes "does not name a type".
enum ChargeStatus : uint8_t { CHG_NOT_CHARGING = 0, CHG_CHARGING = 1, CHG_FULL = 2 };
enum EncoderState : uint8_t { ENC_OK = 100, ENC_NONE = 91, ENC_READ_FAIL = 80 };

BleKeyboard bleKeyboard("ChainScroll", "M5Stack", 100);
Preferences blackboxPrefs;

Chain chainRight;
Chain chainLeft;

struct BusState {
  Chain* bus;
  const char* name;
  device_list_t* devices = nullptr;
  uint8_t encoder_id = 0;
  bool has_encoder = false;
  uint8_t read_failures = 0;
  unsigned long last_scan = 0;
  unsigned long led_until = 0;
};

BusState busRight{&chainRight, "RIGHT"};
BusState busLeft{&chainLeft, "LEFT"};

bool reverseScroll = false;
bool key1Prev = false;
bool key2Prev = false;
bool lastBleConnected = false;
unsigned long lastStatus = 0;
unsigned long key1PressedAt = 0;
unsigned long key2PressedAt = 0;
unsigned long key1LastRepeat = 0;
unsigned long key2LastRepeat = 0;
char bleDeviceName[32] = "ChainScroll";

struct BlackboxRecord {
  uint32_t ms;
  char event[24];
  char detail[72];
};

static void blackboxWrite(const char* event, const char* detail) {
  BlackboxRecord rec{};
  rec.ms = millis();
  snprintf(rec.event, sizeof(rec.event), "%s", event);
  snprintf(rec.detail, sizeof(rec.detail), "%s", detail);

  uint32_t seq = blackboxPrefs.getUInt("seq", 0);
  char key[8];
  snprintf(key, sizeof(key), "r%02u", (unsigned)(seq % BLACKBOX_SIZE));
  blackboxPrefs.putBytes(key, &rec, sizeof(rec));
  blackboxPrefs.putUInt("seq", seq + 1);
}

static void blackboxPrintf(const char* event, const char* fmt, ...) {
  char detail[72];
  va_list args;
  va_start(args, fmt);
  vsnprintf(detail, sizeof(detail), fmt, args);
  va_end(args);
  blackboxWrite(event, detail);
}

static void printBlackbox() {
  uint32_t seq = blackboxPrefs.getUInt("seq", 0);
  uint32_t start = seq > BLACKBOX_SIZE ? seq - BLACKBOX_SIZE : 0;
  Serial.println("[BLACKBOX] recent events:");
  for (uint32_t i = start; i < seq; i++) {
    char key[8];
    snprintf(key, sizeof(key), "r%02u", (unsigned)(i % BLACKBOX_SIZE));
    BlackboxRecord rec{};
    if (blackboxPrefs.getBytes(key, &rec, sizeof(rec)) == sizeof(rec)) {
      Serial.printf("  #%lu +%lums %-12s %s\n",
                    (unsigned long)i,
                    (unsigned long)rec.ms,
                    rec.event,
                    rec.detail);
    }
  }
}

// 64-sample average ADC read. Single analogRead() bounces ±50 mV on this board.
// Matches M5DualKey-UserDemo (m5stack official) adc_detect.c sample-count = 64.
static int readAdcAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 64; i++) sum += analogRead(pin);
  return (int)(sum / 64);
}

// 1.51 = (51 kΩ + 100 kΩ) / 100 kΩ — official divider on VBAT / VBUS sense lines.
// The CHRG sense line is NOT divided (read directly 0–3.3 V).
static float readScaledAdc(int pin) {
  return readAdcAvg(pin) / 4095.0f * 3.3f * 1.51f;
}

static float readChrgVolts() {
  return readAdcAvg(PIN_ADC_CHRG) / 4095.0f * 3.3f;
}

// Official M5DualKey-UserDemo TP4057 charge-pin thresholds (mV):
//   > 3000 = Not Charging   (1.9–3.0 V = Fully Charged, 1.4–1.9 V = Charging)
static ChargeStatus chargeStatus() {
  float mv = readChrgVolts() * 1000.0f;
  if (mv > 3000.0f) return CHG_NOT_CHARGING;
  if (mv > 1900.0f) return CHG_FULL;
  if (mv > 1400.0f) return CHG_CHARGING;
  return CHG_NOT_CHARGING;  // < 1.4 V = unknown, treat as not charging
}

static const char* chargeStatusStr(ChargeStatus s) {
  switch (s) {
    case CHG_FULL: return "full";
    case CHG_CHARGING: return "charging";
    default: return "off";
  }
}

// Li-Po voltage → percent, official M5DualKey curve (linear interpolation),
// separate charging-vs-discharging tables.
static int computeBatteryPercent(float vbat, bool isCharging) {
  struct Pt { float v; int p; };
  static const Pt chrg[]    = {{3.40f, 0}, {3.61f, 25}, {3.88f, 50}, {4.12f, 75}, {4.20f, 100}};
  static const Pt dischrg[] = {{3.33f, 0}, {3.55f, 25}, {3.81f, 50}, {4.07f, 75}, {4.20f, 100}};
  const Pt* t = isCharging ? chrg : dischrg;
  if (vbat <= t[0].v) return 0;
  if (vbat >= t[4].v) return 100;
  for (int i = 0; i < 4; i++) {
    if (vbat >= t[i].v && vbat < t[i + 1].v) {
      float rv = t[i + 1].v - t[i].v;
      float rp = (float)(t[i + 1].p - t[i].p);
      return (int)(t[i].p + (vbat - t[i].v) * rp / rv);
    }
  }
  return 100;
}

// Push the real Li-Po percent to BLE Battery Service (was previously occupied
// by encoder-detection diagnostic codes 100/91/90 — moved those to serial).
static uint8_t lastBattPct = 255;  // sentinel forces first send
static void updateBleBatteryLevel(uint8_t pct) {
  if (pct == lastBattPct) return;
  lastBattPct = pct;
  bleKeyboard.setBatteryLevel(pct);
}

static const char* switchPosition() {
  if (digitalRead(PIN_SWITCH_BLE) == HIGH) return "BLE";
  if (digitalRead(PIN_SWITCH_WIFI) == HIGH) return "WIFI";
  return "MIDDLE";
}

// Encoder-detection state, ex-`dbg_batt` codes. Reported in serial / blackbox
// only — no longer hijacks the BLE Battery channel.
static uint8_t encoderState = ENC_NONE;

static uint8_t computeEncoderState() {
  if (busLeft.has_encoder || busRight.has_encoder) return ENC_OK;
  return ENC_NONE;
}

static void setEncoderState(uint8_t state) {
  if (state == encoderState) return;
  encoderState = state;
  Serial.printf("[ENC] state=%u\n", state);
}

static void freeDeviceList(BusState& bs) {
  if (!bs.devices) return;
  free(bs.devices->devices);
  free(bs.devices);
  bs.devices = nullptr;
}

static void clearEncoderLed(BusState& bs) {
  if (!bs.has_encoder) return;
  uint8_t op = 0;
  bs.bus->setRGBLight(bs.encoder_id, 0, &op);
}

static void setEncoderLed(BusState& bs, uint8_t r, uint8_t g, uint8_t b) {
  if (!bs.has_encoder) return;
  uint8_t op = 0;
  uint8_t rgb[3] = {r, g, b};
  bs.bus->setRGBLight(bs.encoder_id, 50, &op);
  bs.bus->setRGBValue(bs.encoder_id, 0, 1, rgb, 3, &op);
  bs.led_until = millis() + LED_TIMEOUT_MS;
}

static void scanBus(BusState& bs) {
  bs.last_scan = millis();
  bs.has_encoder = false;
  bs.encoder_id = 0;
  bs.read_failures = 0;
  freeDeviceList(bs);

  Serial.printf("[%s] scanning...\n", bs.name);
  if (!bs.bus->isDeviceConnected()) {
    Serial.printf("[%s] no device\n", bs.name);
    blackboxPrintf("scan-none", "%s sw=%s vb=%.2f vu=%.2f",
                   bs.name, switchPosition(), readScaledAdc(PIN_ADC_BATT), readScaledAdc(PIN_ADC_VBUS));
    return;
  }

  uint16_t count = 0;
  if (bs.bus->getDeviceNum(&count) != CHAIN_OK || count == 0) {
    Serial.printf("[%s] no devices\n", bs.name);
    blackboxPrintf("scan-empty", "%s sw=%s vb=%.2f vu=%.2f",
                   bs.name, switchPosition(), readScaledAdc(PIN_ADC_BATT), readScaledAdc(PIN_ADC_VBUS));
    return;
  }

  bs.devices = (device_list_t*)malloc(sizeof(device_list_t));
  if (!bs.devices) return;
  bs.devices->count = count;
  bs.devices->devices = (device_info_t*)malloc(sizeof(device_info_t) * count);
  if (!bs.devices->devices) {
    freeDeviceList(bs);
    return;
  }

  if (!bs.bus->getDeviceList(bs.devices)) {
    freeDeviceList(bs);
    return;
  }

  Serial.printf("[%s] %u device(s)\n", bs.name, count);
  for (uint8_t i = 0; i < count; i++) {
    device_info_t& dev = bs.devices->devices[i];
    Serial.printf("  id=%u type=0x%02X\n", dev.id, dev.device_type);
    if (dev.device_type == CHAIN_ENCODER_TYPE_CODE) {
      bs.encoder_id = dev.id;
      bs.has_encoder = true;
      blackboxPrintf("encoder", "%s id=%u sw=%s vb=%.2f vu=%.2f",
                     bs.name, bs.encoder_id, switchPosition(), readScaledAdc(PIN_ADC_BATT), readScaledAdc(PIN_ADC_VBUS));
      uint8_t op = 0;
      bs.bus->setEncoderButtonTriggerInterval(bs.encoder_id,
                                              BUTTON_DOUBLE_CLICK_TIME_500MS,
                                              BUTTON_LONG_PRESS_TIME_3S,
                                              &op);
      bs.bus->setEncoderABDirect(bs.encoder_id, ENCODER_AB, &op);
      clearEncoderLed(bs);
    }
  }
}

static void sendScroll(int8_t amount) {
  if (reverseScroll) amount = -amount;

  if (bleKeyboard.isConnected()) {
    bleKeyboard.sendMouseScroll(amount);
    Serial.printf("[BLE] scroll %d\n", amount);
  } else {
    Serial.printf("[BLE] not connected, would scroll %d\n", amount);
  }
}

static void pollEncoder(BusState& bs) {
  if (!bs.has_encoder) {
    if (millis() - bs.last_scan > RESCAN_INTERVAL_MS) scanBus(bs);
    return;
  }

  int16_t inc = 0;
  chain_status_t status = bs.bus->getEncoderIncValue(bs.encoder_id, &inc);
  if (status != CHAIN_OK) {
    bs.read_failures++;
    if (bs.read_failures >= 10) {
      Serial.printf("[%s] encoder read failed repeatedly, rescan bus (status=%d)\n", bs.name, status);
      blackboxPrintf("read-fail", "%s st=%d sw=%s vb=%.2f vu=%.2f",
                     bs.name, status, switchPosition(), readScaledAdc(PIN_ADC_BATT), readScaledAdc(PIN_ADC_VBUS));
      setEncoderState(ENC_READ_FAIL);
      bs.has_encoder = false;
      bs.encoder_id = 0;
      bs.read_failures = 0;
      scanBus(bs);
    }
    return;
  }

  bs.read_failures = 0;
  if (inc != 0) {
    int16_t scaled = inc * SCROLL_STEP;
    if (scaled > 127) scaled = 127;
    if (scaled < -127) scaled = -127;
    Serial.printf("[%s] encoder inc=%d scroll=%d\n", bs.name, inc, scaled);
    sendScroll((int8_t)scaled);
    setEncoderLed(bs, inc > 0 ? 0 : 0, inc > 0 ? 80 : 0, inc > 0 ? 0 : 80);
  }

  chain_button_press_type_t pt;
  while (bs.bus->getEncoderButtonPressStatus(bs.encoder_id, &pt)) {
    if (pt == CHAIN_BUTTON_PRESS_SINGLE) {
      reverseScroll = !reverseScroll;
      Serial.printf("[%s] reverseScroll=%s\n", bs.name, reverseScroll ? "true" : "false");
      setEncoderLed(bs, 80, 0, 80);
    } else if (pt == CHAIN_BUTTON_PRESS_DOUBLE) {
      reverseScroll = false;
      Serial.printf("[%s] reverseScroll reset\n", bs.name);
      setEncoderLed(bs, 0, 80, 80);
    } else if (pt == CHAIN_BUTTON_PRESS_LONG) {
      Serial.printf("[%s] long press: rescan bus\n", bs.name);
      scanBus(bs);
    }
  }

  if (bs.led_until && millis() > bs.led_until) {
    clearEncoderLed(bs);
    bs.led_until = 0;
  }
}

static void pollManualButtons() {
  unsigned long now = millis();
  bool k1 = digitalRead(PIN_KEY1) == LOW;
  bool k2 = digitalRead(PIN_KEY2) == LOW;

  if (k1 && !key1Prev) {
    Serial.println("[KEY1] manual scroll down");
    sendScroll(-SCROLL_STEP);
    key1PressedAt = now;
    key1LastRepeat = now;
  }
  if (k2 && !key2Prev) {
    Serial.println("[KEY2] manual scroll up");
    sendScroll(SCROLL_STEP);
    key2PressedAt = now;
    key2LastRepeat = now;
  }

  if (k1 && key1PressedAt > 0 &&
      now - key1PressedAt >= KEY_REPEAT_DELAY_MS &&
      now - key1LastRepeat >= KEY_REPEAT_RATE_MS) {
    sendScroll(-SCROLL_STEP);
    key1LastRepeat = now;
  }

  if (k2 && key2PressedAt > 0 &&
      now - key2PressedAt >= KEY_REPEAT_DELAY_MS &&
      now - key2LastRepeat >= KEY_REPEAT_RATE_MS) {
    sendScroll(SCROLL_STEP);
    key2LastRepeat = now;
  }

  if (!k1) key1PressedAt = 0;
  if (!k2) key2PressedAt = 0;

  key1Prev = k1;
  key2Prev = k2;
}

static void printStatus() {
  bool connected = bleKeyboard.isConnected();
  if (connected != lastBleConnected) {
    Serial.printf("[BLE] %s\n", connected ? "connected" : "disconnected");
    lastBleConnected = connected;
  }

  if (millis() - lastStatus >= STATUS_INTERVAL_MS) {
    lastStatus = millis();
    setEncoderState(computeEncoderState());

    float vbat = readScaledAdc(PIN_ADC_BATT);
    float vbus = readScaledAdc(PIN_ADC_VBUS);
    ChargeStatus cs = chargeStatus();
    // If hardware says fully charged, force 100 % (matches M5DualKey-UserDemo).
    uint8_t pct = (cs == CHG_FULL) ? 100
                  : (uint8_t)computeBatteryPercent(vbat, cs == CHG_CHARGING);
    updateBleBatteryLevel(pct);

    Serial.printf("[STATUS] ble=%s switch=%s right=%s left=%s reverse=%s "
                  "batt=%u%% vbat=%.2f vbus=%.2f chg=%s enc=%u\n",
                  connected ? "connected" : "advertising",
                  switchPosition(),
                  busRight.has_encoder ? "encoder" : "none",
                  busLeft.has_encoder ? "encoder" : "none",
                  reverseScroll ? "true" : "false",
                  pct, vbat, vbus, chargeStatusStr(cs), encoderState);
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  blackboxPrefs.begin("scrollbb", false);
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(bleDeviceName, sizeof(bleDeviceName), "ChainScroll-%02X%02X", mac[4], mac[5]);

  Serial.println("\n=== ChainScroll BLE wheel test ===");
  Serial.printf("BLE name: %s\n", bleDeviceName);
  printBlackbox();

  pinMode(PIN_KEY1, INPUT_PULLUP);
  pinMode(PIN_KEY2, INPUT_PULLUP);
  pinMode(PIN_SWITCH_BLE, INPUT);
  pinMode(PIN_SWITCH_WIFI, INPUT);
  pinMode(PIN_ADC_CHRG, INPUT);
  pinMode(PIN_ADC_BATT, INPUT);
  pinMode(PIN_ADC_VBUS, INPUT);
  blackboxPrintf("boot", "sw=%s vb=%.2f vu=%.2f", switchPosition(), readScaledAdc(PIN_ADC_BATT), readScaledAdc(PIN_ADC_VBUS));

  chainRight.begin(&Serial1, 115200, RIGHT_RXD, RIGHT_TXD);
  chainLeft.begin(&Serial2, 115200, LEFT_RXD, LEFT_TXD);
  delay(200);

  scanBus(busRight);
  scanBus(busLeft);

  bleKeyboard.setName(bleDeviceName);
  bleKeyboard.begin();
  Serial.printf("BLE advertising as %s. Pair it from macOS Bluetooth settings.\n", bleDeviceName);
}

void loop() {
  printStatus();
  pollManualButtons();
  pollEncoder(busRight);
  pollEncoder(busLeft);
  delay(10);
}
