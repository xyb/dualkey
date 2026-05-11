// 最小串口测试 — 不依赖 M5Chain，用于判断 USB CDC 是否正常
#include <Arduino.h>

constexpr int PIN_KEY1 = 0;
constexpr int PIN_KEY2 = 17;

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_KEY1, INPUT_PULLUP);
  pinMode(PIN_KEY2, INPUT_PULLUP);
}

unsigned long lastTick = 0;
bool k1Prev = false, k2Prev = false;

void loop() {
  unsigned long now = millis();
  if (now - lastTick >= 1000) {
    Serial.printf("tick %lu\n", now / 1000);
    lastTick = now;
  }
  bool k1 = digitalRead(PIN_KEY1) == LOW;
  bool k2 = digitalRead(PIN_KEY2) == LOW;
  if (k1 != k1Prev) { Serial.printf("KEY1 %s\n", k1 ? "DOWN" : "up"); k1Prev = k1; }
  if (k2 != k2Prev) { Serial.printf("KEY2 %s\n", k2 ? "DOWN" : "up"); k2Prev = k2; }
  delay(10);
}
