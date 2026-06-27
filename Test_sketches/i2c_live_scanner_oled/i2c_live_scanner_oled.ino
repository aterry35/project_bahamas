/*
 * ESP32-S3 live I2C scanner shown on the OLED.
 *
 * Purpose:
 *   Prove whether the MPU-6050 is electrically present on the same I2C bus
 *   as the working OLED.
 *
 * Wiring:
 *   OLED SDA + MPU SDA -> GPIO11
 *   OLED SCL + MPU SCL -> GPIO12
 *   OLED/MPU VCC       -> 3V3
 *   OLED/MPU GND       -> GND
 *   MPU AD0            -> GND for 0x68, or 3V3 for 0x69
 */

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

#define I2C_SDA 11
#define I2C_SCL 12
#define I2C_CLOCK_HZ 50000

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled_ssd1306(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled_sh1106(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);
U8G2_SSD1309_128X64_NONAME0_F_HW_I2C oled_ssd1309(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);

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
int activeDriver = 0;

uint8_t addrs[16];
uint8_t addrCount = 0;
uint32_t scanCount = 0;
uint32_t lastScanMs = 0;
uint32_t lastDriverSwitchMs = 0;

bool hasAddr(uint8_t addr) {
  for (uint8_t i = 0; i < addrCount; i++) {
    if (addrs[i] == addr) return true;
  }
  return false;
}

void scanBus() {
  addrCount = 0;
  scanCount++;

  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0 && addrCount < sizeof(addrs)) {
      addrs[addrCount++] = addr;
    }
    delay(1);
  }
}

void beginDisplay() {
  U8G2 *display = drivers[activeDriver];
  display->setBusClock(I2C_CLOCK_HZ);
  display->begin();
  display->setContrast(255);
  display->clearBuffer();
  display->sendBuffer();
}

void formatAddrLine(char *out, size_t outLen) {
  if (addrCount == 0) {
    snprintf(out, outLen, "none");
    return;
  }

  size_t used = 0;
  for (uint8_t i = 0; i < addrCount && used < outLen; i++) {
    used += snprintf(out + used, outLen - used, "%s%02X", i ? " " : "", addrs[i]);
  }
}

void drawDisplay() {
  U8G2 *display = drivers[activeDriver];
  char line[40];
  char addrLine[40];
  formatAddrLine(addrLine, sizeof(addrLine));

  bool oledSeen = hasAddr(0x3C) || hasAddr(0x3D);
  bool mpuSeen = hasAddr(0x68) || hasAddr(0x69);

  display->clearBuffer();
  display->setFont(u8g2_font_6x12_tf);
  display->drawStr(0, 10, "LIVE I2C SCAN");

  snprintf(line, sizeof(line), "drv:%s #%lu", driverLabels[activeDriver], scanCount);
  display->drawStr(0, 22, line);

  snprintf(line, sizeof(line), "SDA11 SCL12");
  display->drawStr(0, 34, line);

  display->drawStr(0, 46, addrLine);

  snprintf(line, sizeof(line), "OLED:%s MPU:%s", oledSeen ? "OK" : "NO", mpuSeen ? "OK" : "NO");
  display->drawStr(0, 58, line);

  display->sendBuffer();
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(I2C_SDA, INPUT_PULLUP);
  pinMode(I2C_SCL, INPUT_PULLUP);
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  Wire.setTimeOut(50);

  beginDisplay();
  scanBus();
  drawDisplay();

  Serial.println("ESP32-S3 live I2C scanner on SDA=GPIO11 SCL=GPIO12");
}

void loop() {
  uint32_t now = millis();

  if (now - lastScanMs >= 1000) {
    lastScanMs = now;
    scanBus();
    drawDisplay();

    Serial.print("I2C:");
    for (uint8_t i = 0; i < addrCount; i++) {
      Serial.printf(" 0x%02X", addrs[i]);
    }
    if (addrCount == 0) Serial.print(" none");
    Serial.println();
  }

  if (now - lastDriverSwitchMs >= 10000) {
    lastDriverSwitchMs = now;
    activeDriver = (activeDriver + 1) % driverCount;
    beginDisplay();
    drawDisplay();
  }
}
