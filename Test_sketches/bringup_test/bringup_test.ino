/*
 * Roll/Pitch Monitor POC — Bring-up Test
 * Target : ESP32-S3 DevKitC-1  (flash via the UART / CP2102 USB-C port)
 * Tests  : ST7789 2.0" TFT display + EC11 encoder (turn) + PSH (knob press) + KEY0 button
 *
 * Pin map (matches Display_Board_Connections sheet / SDD §9.1):
 *   Display:  SCL/SCK=12  SDA/MOSI=11  RES=18  DC=17  CS=10  BLK=21   (MISO 13 unused by TFT)
 *   Inputs :  TRA(encA)=4  TRB(encB)=5  PSH(knob press)=6  KEY0(button)=7
 *
 * What you should see:
 *   1. Boot: red/green/blue colour bars + text  -> DISPLAY OK
 *   2. Live screen:
 *        - "Knob count" changes as you TURN the knob (CW = up, CCW = down)
 *        - "PSH" shows PRESSED + "seen OK" when you press the knob in
 *        - "KEY0" shows PRESSED + "seen OK" when you press the button
 *   3. Same data prints on Serial @115200.
 *
 * Library: "GFX Library for Arduino"  (arduino-cli lib install "GFX Library for Arduino")
 */

#include <Arduino_GFX_Library.h>

// RGB565 colour constants. Some Arduino_GFX versions do not export
// TFT-style colour names globally, so keep the bring-up sketch self-contained.
#ifndef BLACK
#define BLACK   0x0000
#define BLUE    0x001F
#define RED     0xF800
#define GREEN   0x07E0
#define CYAN    0x07FF
#define WHITE   0xFFFF
#define YELLOW  0xFFE0
#endif

// ---------- pin map ----------
#define TFT_SCK   12
#define TFT_MOSI  11
#define TFT_MISO  13     // not used by the TFT, harmless to list
#define TFT_DC    17
#define TFT_CS    10
#define TFT_RST   18
#define TFT_BLK   21
#define ENC_A      4     // TRA
#define ENC_B      5     // TRB
#define ENC_SW     6     // PSH (knob press)
#define KEY0       7     // KO  (button)

// ---------- display ----------
Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO);
// ST7789, rotation 1 = landscape 320x240, IPS=true (set false if colours look inverted)
Arduino_GFX *gfx = new Arduino_ST7789(bus, TFT_RST, 1 /*rotation*/, true /*IPS*/);

// ---------- state ----------
volatile long encCount = 0;
int  lastA   = HIGH;
bool pshSeen = false, keySeen = false;

void drawStatic() {
  gfx->fillScreen(BLACK);
  gfx->setTextColor(CYAN);  gfx->setTextSize(2);
  gfx->setCursor(6, 4);   gfx->println("BRING-UP TEST");
  gfx->setTextColor(WHITE);
  gfx->setCursor(6, 40);  gfx->print("Knob count:");
  gfx->setCursor(6, 92);  gfx->print("PSH (press knob):");
  gfx->setCursor(6, 144); gfx->print("KEY0 (button):");
  gfx->setTextSize(1); gfx->setTextColor(0x7BEF);
  gfx->setCursor(6, 214); gfx->print("Turn the knob & press both. Serial @115200.");
}

void readEncoder() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {                         // edge on phase A
    if (digitalRead(ENC_B) != a) encCount++;   // one direction
    else                         encCount--;   // the other
    lastA = a;
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) {
    delay(10);
  }
  delay(300);
  Serial.println("\n=== Roll/Pitch POC bring-up test ===");
  Serial.println("Display pins: SCK=12 MOSI=11 RST=18 DC=17 CS=10 BLK=21");

  pinMode(TFT_CS, OUTPUT);  digitalWrite(TFT_CS, HIGH);
  pinMode(TFT_RST, OUTPUT); digitalWrite(TFT_RST, HIGH);
  pinMode(TFT_BLK, OUTPUT); digitalWrite(TFT_BLK, HIGH);  // backlight on
  pinMode(ENC_A,  INPUT_PULLUP);
  pinMode(ENC_B,  INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0,   INPUT_PULLUP);
  lastA = digitalRead(ENC_A);

  // Conservative SPI speed for jumper-wire bring-up. Increase later after the
  // display is proven.
  if (!gfx->begin(4000000)) Serial.println("gfx->begin() FAILED (check wiring/driver)");
  else Serial.println("gfx->begin() OK");

  // ---- display self-test: colour bars ----
  gfx->fillScreen(BLACK);
  gfx->fillRect(0,   0, 107, 44, RED);
  gfx->fillRect(107, 0, 106, 44, GREEN);
  gfx->fillRect(213, 0, 107, 44, BLUE);
  gfx->setTextColor(WHITE); gfx->setTextSize(2);
  gfx->setCursor(8, 60);  gfx->println("DISPLAY OK if you");
  gfx->setCursor(8, 84);  gfx->println("see R / G / B bars");
  Serial.println("Boot: if R/G/B bars + text show -> DISPLAY OK");
  delay(1800);

  drawStatic();
}

void loop() {
  readEncoder();
  bool psh = (digitalRead(ENC_SW) == LOW);
  bool key = (digitalRead(KEY0)   == LOW);
  if (psh) pshSeen = true;
  if (key) keySeen = true;

  static long     lastShown = -999999;
  static bool     lastPsh = false, lastKey = false;
  static uint32_t t = 0;

  if (encCount != lastShown || psh != lastPsh || key != lastKey || millis() - t > 500) {
    t = millis(); lastShown = encCount; lastPsh = psh; lastKey = key;

    gfx->fillRect(6, 64, 314, 24, BLACK);
    gfx->setTextSize(3); gfx->setTextColor(YELLOW);
    gfx->setCursor(6, 62); gfx->print(encCount);

    gfx->fillRect(6, 116, 314, 22, BLACK);
    gfx->setTextSize(2); gfx->setTextColor(psh ? GREEN : RED);
    gfx->setCursor(6, 116); gfx->print(psh ? "PRESSED" : "released");
    if (pshSeen) { gfx->setTextColor(GREEN); gfx->setCursor(190, 116); gfx->print("seen OK"); }

    gfx->fillRect(6, 168, 314, 22, BLACK);
    gfx->setTextColor(key ? GREEN : RED);
    gfx->setCursor(6, 168); gfx->print(key ? "PRESSED" : "released");
    if (keySeen) { gfx->setTextColor(GREEN); gfx->setCursor(190, 168); gfx->print("seen OK"); }

    Serial.printf("knob=%ld  PSH=%d(%s)  KEY0=%d(%s)\n",
                  encCount, psh, pshSeen ? "seen" : "-", key, keySeen ? "seen" : "-");
  }
  delay(2);
}
