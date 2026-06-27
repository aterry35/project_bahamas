/*
 * ESP8266 U8g2 SPI display probe.
 *
 * This checks whether the display board is actually a small 128x64 SPI
 * OLED/LCD rather than an ST7789 TFT.
 *
 * Wiring:
 *   Display SCL/SCK  -> ESP8266 D5 / GPIO14
 *   Display SDA/MOSI -> ESP8266 D7 / GPIO13
 *   Display RES/RST  -> ESP8266 D4 / GPIO2
 *   Display DC       -> ESP8266 D2 / GPIO4
 *   Display CS       -> ESP8266 D1 / GPIO5
 *   Display BLK/LED  -> ESP8266 D6 / GPIO12, or 3V3 if hard-wired on
 *   Display VDD      -> 3V3
 *   Display GND      -> GND
 */

#include <Arduino.h>
#include <U8g2lib.h>

#define TFT_SCK   D5
#define TFT_MOSI  D7
#define TFT_RST   D4
#define TFT_DC    D2
#define TFT_CS    D1
#define TFT_BLK   D6

U8G2_ST7565_ZOLEN_128X64_F_4W_SW_SPI d_st7565(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_UC1601_128X64_F_4W_SW_SPI d_uc1601(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_UC1628_128X64_F_4W_SW_SPI d_uc1628(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SSD1306_128X64_NONAME_F_4W_SW_SPI d_ssd1306(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SH1106_128X64_NONAME_F_4W_SW_SPI d_sh1106(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SSD1309_128X64_NONAME0_F_4W_SW_SPI d_ssd1309(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);

U8G2 *drivers[] = {
    &d_st7565,
    &d_uc1601,
    &d_uc1628,
    &d_ssd1306,
    &d_sh1106,
    &d_ssd1309,
};

const char *labels[] = {
    "ST7565 ZOLEN",
    "UC1601 128x64",
    "UC1628 128x64",
    "SSD1306 128x64",
    "SH1106 128x64",
    "SSD1309 128x64",
};

const int driverCount = sizeof(drivers) / sizeof(drivers[0]);
int activeDriver = 0;
uint32_t lastSwitchMs = 0;

void blinkBacklight(int count, int onMs = 90, int offMs = 90) {
  for (int i = 0; i < count; i++) {
    digitalWrite(TFT_BLK, HIGH);
    delay(onMs);
    digitalWrite(TFT_BLK, LOW);
    delay(offMs);
  }
}

void drawProbe(U8G2 *u8g2, const char *label, int index) {
  u8g2->clearBuffer();
  u8g2->setFont(u8g2_font_6x12_tf);
  u8g2->drawStr(0, 11, "ESP8266 SPI probe");
  u8g2->drawStr(0, 27, label);
  char line[32];
  snprintf(line, sizeof(line), "driver %d/%d", index + 1, driverCount);
  u8g2->drawStr(0, 43, line);
  u8g2->drawFrame(0, 52, 128, 12);
  u8g2->drawBox(2 + (index * 18), 54, 14, 8);
  u8g2->sendBuffer();
}

void beginCurrentDriver() {
  U8G2 *u8g2 = drivers[activeDriver];
  u8g2->begin();
  u8g2->setContrast(255);
  drawProbe(u8g2, labels[activeDriver], activeDriver);
}

void setup() {
  pinMode(TFT_BLK, OUTPUT);
  blinkBacklight(5);
  digitalWrite(TFT_BLK, HIGH);

  beginCurrentDriver();
  lastSwitchMs = millis();
}

void loop() {
  digitalWrite(TFT_BLK, HIGH);

  if (millis() - lastSwitchMs >= 5000) {
    activeDriver = (activeDriver + 1) % driverCount;
    beginCurrentDriver();
    lastSwitchMs = millis();
  }
}
