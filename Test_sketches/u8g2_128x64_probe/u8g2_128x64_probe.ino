/*
 * 128x64 SPI display probe for the EC11 display board.
 *
 * The Manuals+ page for this board family lists the panel as 128x64 even
 * though the header uses TFT-like names: SCL/SDA/RES/DC/CS/BLK. This sketch
 * tests likely monochrome LCD/OLED controllers through U8g2.
 */

#include <Arduino.h>
#include <U8g2lib.h>

#define TFT_SCK   12
#define TFT_MOSI  11
#define TFT_DC    17
#define TFT_CS    10
#define TFT_RST   18
#define TFT_BLK   21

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

void drawProbe(U8G2 *u8g2, const char *label, int index) {
  u8g2->clearBuffer();
  u8g2->setFont(u8g2_font_6x12_tf);
  u8g2->drawStr(0, 11, "128x64 display probe");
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
  const char *label = labels[activeDriver];

  Serial.printf("Trying %s\n", label);
  u8g2->begin();
  u8g2->setContrast(255);
  drawProbe(u8g2, label, activeDriver);
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) {
    delay(10);
  }

  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_BLK, HIGH);

  Serial.println("\n=== U8g2 128x64 display probe ===");
  Serial.println("Pins: SCK=12 MOSI=11 RST=18 DC=17 CS=10 BLK=21");
  beginCurrentDriver();
  lastSwitchMs = millis();
}

void loop() {
  if (millis() - lastSwitchMs >= 5000) {
    activeDriver = (activeDriver + 1) % driverCount;
    beginCurrentDriver();
    lastSwitchMs = millis();
  }
}
