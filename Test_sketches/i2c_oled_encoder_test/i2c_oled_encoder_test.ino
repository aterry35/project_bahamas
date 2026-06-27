/*
 * ESP32-S3 I2C OLED + EC11 encoder/button test.
 *
 * Wiring:
 *   OLED SDA -> GPIO11
 *   OLED SCL -> GPIO12
 *   OLED VCC -> 3V3
 *   OLED GND -> GND
 *
 *   TRA / encoder A   -> GPIO4
 *   TRB / encoder B   -> GPIO5
 *   PSH / knob switch -> GPIO6
 *   KEY0 button       -> GPIO7
 *
 * Expected:
 *   The screen cycles common 128x64 I2C OLED drivers every 8 seconds:
 *   SSD1306, SH1106, SSD1309. The matching driver should show live input data.
 */

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

#define OLED_SDA 11
#define OLED_SCL 12

#define ENC_A   4
#define ENC_B   5
#define ENC_SW  6
#define KEY0    7

// Software I2C forces the selected pins, independent of ESP32 Wire defaults.
U8G2_SSD1306_128X64_NONAME_F_SW_I2C oled_ssd1306(
    U8G2_R0, OLED_SCL, OLED_SDA, U8X8_PIN_NONE);
U8G2_SH1106_128X64_NONAME_F_SW_I2C oled_sh1106(
    U8G2_R0, OLED_SCL, OLED_SDA, U8X8_PIN_NONE);
U8G2_SSD1309_128X64_NONAME0_F_SW_I2C oled_ssd1309(
    U8G2_R0, OLED_SCL, OLED_SDA, U8X8_PIN_NONE);

U8G2 *drivers[] = {
    &oled_ssd1306,
    &oled_sh1106,
    &oled_ssd1309,
};

const char *driverLabels[] = {
    "SSD1306",
    "SH1106",
    "SSD1309",
};

const int driverCount = sizeof(drivers) / sizeof(drivers[0]);

uint8_t foundAddrs[8];
uint8_t foundCount = 0;
int activeDriver = 0;
uint32_t lastDriverSwitchMs = 0;
uint32_t lastDrawMs = 0;
uint32_t lastSerialMs = 0;

long encoderCount = 0;
int lastA = HIGH;

bool lastPsh = false;
bool lastKey = false;
uint32_t pshPressCount = 0;
uint32_t keyPressCount = 0;
uint32_t lastPshEdgeMs = 0;
uint32_t lastKeyEdgeMs = 0;

void scanI2cBus() {
  foundCount = 0;
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(100000);
  delay(50);

  Serial.println("I2C scan on SDA=GPIO11 SCL=GPIO12");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      if (foundCount < sizeof(foundAddrs)) {
        foundAddrs[foundCount] = addr;
      }
      foundCount++;
      Serial.printf("  found 0x%02X\n", addr);
    }
    delay(2);
  }

  if (foundCount == 0) {
    Serial.println("  no I2C devices found");
  }
}

void beginActiveDisplay() {
  U8G2 *display = drivers[activeDriver];
  display->begin();
  display->setContrast(255);
  display->clearBuffer();
  display->sendBuffer();

  Serial.printf("Trying OLED driver: %s\n", driverLabels[activeDriver]);
}

void readEncoder() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {
    if (a == LOW) {
      if (digitalRead(ENC_B) == HIGH) {
        encoderCount++;
      } else {
        encoderCount--;
      }
    }
    lastA = a;
  }
}

void readButtons() {
  bool psh = digitalRead(ENC_SW) == LOW;
  bool key = digitalRead(KEY0) == LOW;
  uint32_t now = millis();

  if (psh != lastPsh && now - lastPshEdgeMs > 30) {
    lastPshEdgeMs = now;
    lastPsh = psh;
    if (psh) {
      pshPressCount++;
    }
  }

  if (key != lastKey && now - lastKeyEdgeMs > 30) {
    lastKeyEdgeMs = now;
    lastKey = key;
    if (key) {
      keyPressCount++;
    }
  }
}

void formatI2cAddrs(char *out, size_t outLen) {
  if (foundCount == 0) {
    snprintf(out, outLen, "I2C: none");
    return;
  }

  size_t used = snprintf(out, outLen, "I2C:");
  uint8_t shown = min<uint8_t>(foundCount, sizeof(foundAddrs));
  for (uint8_t i = 0; i < shown && used < outLen; i++) {
    used += snprintf(out + used, outLen - used, " %02X", foundAddrs[i]);
  }
  if (foundCount > shown && used < outLen) {
    snprintf(out + used, outLen - used, " +%u", foundCount - shown);
  }
}

void drawDisplay() {
  U8G2 *display = drivers[activeDriver];
  char line[32];
  char addrLine[32];

  formatI2cAddrs(addrLine, sizeof(addrLine));

  display->clearBuffer();
  display->setFont(u8g2_font_6x12_tf);

  snprintf(line, sizeof(line), "%s GPIO11/12", driverLabels[activeDriver]);
  display->drawStr(0, 10, line);
  display->drawStr(0, 22, addrLine);

  snprintf(line, sizeof(line), "ENC: %ld", encoderCount);
  display->drawStr(0, 36, line);

  snprintf(line, sizeof(line), "A:%d B:%d PSH:%s",
           digitalRead(ENC_A), digitalRead(ENC_B), lastPsh ? "ON" : "off");
  display->drawStr(0, 48, line);

  snprintf(line, sizeof(line), "KEY:%s P:%lu K:%lu",
           lastKey ? "ON " : "off", pshPressCount, keyPressCount);
  display->drawStr(0, 60, line);

  display->sendBuffer();
}

void printStatus() {
  Serial.printf("driver=%s encoder=%ld A=%d B=%d PSH=%d psh_count=%lu KEY0=%d key_count=%lu i2c_found=%u\n",
                driverLabels[activeDriver],
                encoderCount,
                digitalRead(ENC_A),
                digitalRead(ENC_B),
                lastPsh,
                pshPressCount,
                lastKey,
                keyPressCount,
                foundCount);
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 1500) {
    delay(10);
  }

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0, INPUT_PULLUP);
  lastA = digitalRead(ENC_A);
  lastPsh = digitalRead(ENC_SW) == LOW;
  lastKey = digitalRead(KEY0) == LOW;

  Serial.println();
  Serial.println("=== ESP32-S3 I2C OLED + encoder/button test ===");
  scanI2cBus();
  beginActiveDisplay();
  lastDriverSwitchMs = millis();
}

void loop() {
  readEncoder();
  readButtons();

  uint32_t now = millis();
  if (now - lastDrawMs >= 100) {
    lastDrawMs = now;
    drawDisplay();
  }

  if (now - lastSerialMs >= 1000) {
    lastSerialMs = now;
    printStatus();
  }

  if (now - lastDriverSwitchMs >= 8000) {
    activeDriver = (activeDriver + 1) % driverCount;
    beginActiveDisplay();
    lastDriverSwitchMs = now;
  }
}
