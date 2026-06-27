/*
 * ESP8266 raw ST7789 display test.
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
 *
 * Expected result:
 *   Backlight blinks five times, then the screen cycles solid colors.
 */

#include <Arduino.h>
#include <SPI.h>

#define TFT_SCK   D5
#define TFT_MOSI  D7
#define TFT_RST   D4
#define TFT_DC    D2
#define TFT_CS    D1
#define TFT_BLK   D6

#define ST7789_SWRESET 0x01
#define ST7789_SLPOUT  0x11
#define ST7789_INVOFF  0x20
#define ST7789_INVON   0x21
#define ST7789_DISPON  0x29
#define ST7789_CASET   0x2A
#define ST7789_RASET   0x2B
#define ST7789_RAMWR   0x2C
#define ST7789_MADCTL  0x36
#define ST7789_COLMOD  0x3A

struct Variant {
  uint8_t spiMode;
  uint8_t madctl;
  bool invert;
  uint16_t color;
};

Variant variants[] = {
    {SPI_MODE0, 0x00, false, 0xF800}, // red
    {SPI_MODE0, 0x08, true,  0x07E0}, // green, BGR + inversion
    {SPI_MODE3, 0x08, true,  0x001F}, // blue
    {SPI_MODE3, 0x00, false, 0xFFFF}, // white
};

uint8_t activeMode = SPI_MODE0;
uint8_t activeVariant = 0;
uint32_t lastVariantMs = 0;

void backlightWrite(bool on) {
  digitalWrite(TFT_BLK, on ? HIGH : LOW);
}

void blinkBacklight(int count, int onMs = 90, int offMs = 90) {
  for (int i = 0; i < count; i++) {
    backlightWrite(true);
    delay(onMs);
    backlightWrite(false);
    delay(offMs);
  }
}

void command(uint8_t cmd) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, LOW);
  digitalWrite(TFT_CS, LOW);
  SPI.transfer(cmd);
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void dataByte(uint8_t value) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  SPI.transfer(value);
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void dataBytes(const uint8_t *data, size_t len) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  for (size_t i = 0; i < len; i++) {
    SPI.transfer(data[i]);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void hardwareReset() {
  digitalWrite(TFT_RST, HIGH);
  delay(20);
  digitalWrite(TFT_RST, LOW);
  delay(100);
  digitalWrite(TFT_RST, HIGH);
  delay(150);
}

void setAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t caset[] = {
      (uint8_t)(x0 >> 8), (uint8_t)x0,
      (uint8_t)(x1 >> 8), (uint8_t)x1,
  };
  uint8_t raset[] = {
      (uint8_t)(y0 >> 8), (uint8_t)y0,
      (uint8_t)(y1 >> 8), (uint8_t)y1,
  };

  command(ST7789_CASET);
  dataBytes(caset, sizeof(caset));
  command(ST7789_RASET);
  dataBytes(raset, sizeof(raset));
  command(ST7789_RAMWR);
}

void fillScreen(uint16_t color) {
  uint8_t hi = color >> 8;
  uint8_t lo = color & 0xFF;

  setAddressWindow(0, 0, 239, 319);

  SPI.beginTransaction(SPISettings(8000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  for (uint32_t i = 0; i < 240UL * 320UL; i++) {
    SPI.transfer(hi);
    SPI.transfer(lo);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void initDisplay(const Variant &v) {
  activeMode = v.spiMode;

  backlightWrite(true);
  hardwareReset();

  command(ST7789_SWRESET);
  delay(150);
  command(ST7789_SLPOUT);
  delay(150);

  command(ST7789_COLMOD);
  dataByte(0x55); // 16-bit RGB565

  command(ST7789_MADCTL);
  dataByte(v.madctl);

  command(v.invert ? ST7789_INVON : ST7789_INVOFF);
  delay(10);
  command(ST7789_DISPON);
  delay(150);

  fillScreen(v.color);
}

void setup() {
  pinMode(TFT_BLK, OUTPUT);
  pinMode(TFT_CS, OUTPUT);
  pinMode(TFT_DC, OUTPUT);
  pinMode(TFT_RST, OUTPUT);

  digitalWrite(TFT_CS, HIGH);
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_RST, HIGH);

  blinkBacklight(5);
  backlightWrite(true);

  SPI.begin();
  initDisplay(variants[activeVariant]);
  lastVariantMs = millis();
}

void loop() {
  backlightWrite(true);

  if (millis() - lastVariantMs >= 5000) {
    activeVariant = (activeVariant + 1) % (sizeof(variants) / sizeof(variants[0]));
    initDisplay(variants[activeVariant]);
    lastVariantMs = millis();
  }
}
