/*
 * Raw ST7789 SPI display test.
 *
 * No TFT_eSPI, no Arduino_GFX, no U8g2. This sends the minimum ST7789 command
 * sequence directly over SPI using safe ESP32-S3-N16R8 pins.
 *
 * Boot: BLK blinks five times.
 * Then: BLK stays on and the sketch retries several ST7789 init variants.
 * If wiring/controller are correct, the screen should fill with solid colours.
 */

#include <Arduino.h>
#include <SPI.h>

#define TFT_SCK   18
#define TFT_MOSI  17
#define TFT_DC    42
#define TFT_CS    10
#define TFT_RST   41
#define TFT_BLK   21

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
  const char *name;
  uint8_t spiMode;
  uint8_t madctl;
  bool invert;
  uint16_t color;
};

Variant variants[] = {
    {"MODE0 RGB INVOFF RED", SPI_MODE0, 0x00, false, 0xF800},
    {"MODE0 BGR INVON GREEN", SPI_MODE0, 0x08, true, 0x07E0},
    {"MODE3 BGR INVON BLUE", SPI_MODE3, 0x08, true, 0x001F},
    {"MODE3 RGB INVOFF WHITE", SPI_MODE3, 0x00, false, 0xFFFF},
};

uint8_t activeMode = SPI_MODE0;
int activeVariant = 0;
uint32_t lastVariantMs = 0;

void blinkBacklight(int count, int onMs = 80, int offMs = 80) {
  for (int i = 0; i < count; i++) {
    digitalWrite(TFT_BLK, HIGH);
    delay(onMs);
    digitalWrite(TFT_BLK, LOW);
    delay(offMs);
  }
}

void spiBegin() {
  SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);
}

void writeByte(uint8_t value) {
  SPI.transfer(value);
}

void command(uint8_t cmd) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, LOW);
  digitalWrite(TFT_CS, LOW);
  writeByte(cmd);
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void dataByte(uint8_t value) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  writeByte(value);
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void dataBytes(const uint8_t *data, size_t len) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, activeMode));
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  for (size_t i = 0; i < len; i++) {
    writeByte(data[i]);
  }
  digitalWrite(TFT_CS, HIGH);
  SPI.endTransaction();
}

void hardwareReset() {
  digitalWrite(TFT_RST, HIGH);
  delay(20);
  digitalWrite(TFT_RST, LOW);
  delay(80);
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
  const uint8_t hi = color >> 8;
  const uint8_t lo = color & 0xFF;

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

  digitalWrite(TFT_BLK, HIGH);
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
  digitalWrite(TFT_BLK, HIGH);

  spiBegin();
  initDisplay(variants[activeVariant]);
  lastVariantMs = millis();
}

void loop() {
  digitalWrite(TFT_BLK, HIGH);

  if (millis() - lastVariantMs >= 5000) {
    activeVariant = (activeVariant + 1) % (int)(sizeof(variants) / sizeof(variants[0]));
    initDisplay(variants[activeVariant]);
    lastVariantMs = millis();
  }
}
