/*
 * TFT controller probe for the Roll/Pitch Monitor POC display board.
 * Target: ESP32-S3
 *
 * Wiring from Display_Board_Connections_ESP32S3_v2:
 *   GND -> GND, VDD -> 3V3
 *   SCL/SCK=12, SDA/MOSI=11, RES=18, DC=17, CS=10, BLK=21
 *
 * This sketch cycles through likely controller/bus combinations. If the
 * screen draws, note the label shown at the top and use that driver in the
 * main bring-up sketch.
 */

#include <Arduino_GFX_Library.h>

#ifndef BLACK
#define BLACK   0x0000
#define BLUE    0x001F
#define RED     0xF800
#define GREEN   0x07E0
#define CYAN    0x07FF
#define WHITE   0xFFFF
#define YELLOW  0xFFE0
#define MAGENTA 0xF81F
#endif

#define TFT_SCK   12
#define TFT_MOSI  11
#define TFT_DC    17
#define TFT_CS    10
#define TFT_RST   18
#define TFT_BLK   21

Arduino_DataBus *hwBus = new Arduino_ESP32SPI(
    TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, GFX_NOT_DEFINED);
Arduino_DataBus *swBus = new Arduino_SWSPI(
    TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, GFX_NOT_DEFINED);

Arduino_GFX *panels[] = {
    new Arduino_ST7789(hwBus, TFT_RST, 1, true, 240, 320),
    new Arduino_ST7789(hwBus, TFT_RST, 1, false, 240, 320),
    new Arduino_ST7789(swBus, TFT_RST, 1, true, 240, 320),
    new Arduino_ILI9341(hwBus, TFT_RST, 1, false, 240, 320),
    new Arduino_ILI9341(swBus, TFT_RST, 1, false, 240, 320),
};

const char *labels[] = {
    "ST7789 HW IPS",
    "ST7789 HW nonIPS",
    "ST7789 SW IPS",
    "ILI9341 HW",
    "ILI9341 SW",
};

uint16_t colours[] = {
    RED,
    GREEN,
    BLUE,
    CYAN,
    MAGENTA,
};

const int panelCount = sizeof(panels) / sizeof(panels[0]);
int activePanel = 0;
uint32_t lastSwitchMs = 0;

void drawProbe(Arduino_GFX *gfx, const char *label, uint16_t colour, int index) {
  gfx->fillScreen(colour);
  gfx->fillRect(0, 0, 320, 54, BLACK);
  gfx->setTextColor(WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(8, 8);
  gfx->print(label);
  gfx->setTextSize(1);
  gfx->setCursor(8, 34);
  gfx->printf("probe %d/%d  SCK12 MOSI11 DC17 CS10 RST18", index + 1, panelCount);

  gfx->fillRect(12, 72, 90, 90, RED);
  gfx->fillRect(112, 72, 90, 90, GREEN);
  gfx->fillRect(212, 72, 90, 90, BLUE);

  gfx->setTextSize(2);
  gfx->setTextColor(BLACK);
  gfx->setCursor(20, 178);
  gfx->print("If visible, note label");
}

void beginCurrentPanel() {
  Arduino_GFX *gfx = panels[activePanel];
  const char *label = labels[activePanel];

  Serial.printf("Trying %s\n", label);
  bool ok = gfx->begin(1000000);
  Serial.printf("%s begin=%s\n", label, ok ? "OK" : "FAIL");
  if (ok) {
    gfx->displayOn();
    drawProbe(gfx, label, colours[activePanel], activePanel);
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) {
    delay(10);
  }

  pinMode(TFT_CS, OUTPUT);
  pinMode(TFT_RST, OUTPUT);
  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(TFT_RST, HIGH);
  digitalWrite(TFT_BLK, HIGH);

  Serial.println("\n=== TFT display probe ===");
  Serial.println("Pins: SCK=12 MOSI=11 RST=18 DC=17 CS=10 BLK=21");
  beginCurrentPanel();
  lastSwitchMs = millis();
}

void loop() {
  if (millis() - lastSwitchMs >= 5000) {
    activePanel = (activePanel + 1) % panelCount;
    beginCurrentPanel();
    lastSwitchMs = millis();
  }
}
