/*
 * Bit-banged ST7789 display test.
 *
 * This removes Arduino hardware SPI from the path. It manually toggles SCK and
 * MOSI slowly on safe ESP32-S3-N16R8 pins, avoiding GPIO11/12 PSRAM conflicts.
 * If this does not draw after rewiring, the remaining suspects are wiring/pin
 * labels or a non-ST7789 controller.
 */

#include <Arduino.h>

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

void blinkBacklight(int count, int onMs = 80, int offMs = 80) {
  for (int i = 0; i < count; i++) {
    digitalWrite(TFT_BLK, HIGH);
    delay(onMs);
    digitalWrite(TFT_BLK, LOW);
    delay(offMs);
  }
}

void pulseClock() {
  digitalWrite(TFT_SCK, HIGH);
  delayMicroseconds(2);
  digitalWrite(TFT_SCK, LOW);
  delayMicroseconds(2);
}

void write8(uint8_t value) {
  for (int bit = 7; bit >= 0; bit--) {
    digitalWrite(TFT_MOSI, (value >> bit) & 1);
    pulseClock();
  }
}

void command(uint8_t cmd) {
  digitalWrite(TFT_DC, LOW);
  digitalWrite(TFT_CS, LOW);
  write8(cmd);
  digitalWrite(TFT_CS, HIGH);
}

void data8(uint8_t value) {
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  write8(value);
  digitalWrite(TFT_CS, HIGH);
}

void dataBytes(const uint8_t *data, size_t len) {
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  for (size_t i = 0; i < len; i++) {
    write8(data[i]);
  }
  digitalWrite(TFT_CS, HIGH);
}

void resetDisplay() {
  digitalWrite(TFT_RST, HIGH);
  delay(20);
  digitalWrite(TFT_RST, LOW);
  delay(100);
  digitalWrite(TFT_RST, HIGH);
  delay(150);
}

void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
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
  setWindow(0, 0, 239, 319);

  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, LOW);
  for (uint32_t i = 0; i < 240UL * 320UL; i++) {
    write8(hi);
    write8(lo);
  }
  digitalWrite(TFT_CS, HIGH);
}

void initSt7789(bool invert, uint8_t madctl) {
  resetDisplay();
  command(ST7789_SWRESET);
  delay(150);
  command(ST7789_SLPOUT);
  delay(150);
  command(ST7789_COLMOD);
  data8(0x55);
  command(ST7789_MADCTL);
  data8(madctl);
  command(invert ? ST7789_INVON : ST7789_INVOFF);
  delay(10);
  command(ST7789_DISPON);
  delay(150);
}

void setup() {
  pinMode(TFT_BLK, OUTPUT);
  pinMode(TFT_SCK, OUTPUT);
  pinMode(TFT_MOSI, OUTPUT);
  pinMode(TFT_DC, OUTPUT);
  pinMode(TFT_CS, OUTPUT);
  pinMode(TFT_RST, OUTPUT);

  digitalWrite(TFT_SCK, LOW);
  digitalWrite(TFT_MOSI, LOW);
  digitalWrite(TFT_DC, HIGH);
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(TFT_RST, HIGH);

  blinkBacklight(5);
  digitalWrite(TFT_BLK, HIGH);

  initSt7789(true, 0x08); // BGR + inversion, matching product-page clue.
}

void loop() {
  digitalWrite(TFT_BLK, HIGH);
  fillScreen(0xF800); // red
  delay(2500);
  fillScreen(0x07E0); // green
  delay(2500);
  fillScreen(0x001F); // blue
  delay(2500);
  fillScreen(0xFFFF); // white
  delay(2500);
}
