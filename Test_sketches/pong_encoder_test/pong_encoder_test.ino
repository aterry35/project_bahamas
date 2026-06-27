/*
 * Display + EC11 encoder Pong bring-up test.
 *
 * The display board uses the same 12-pin header for several module variants.
 * This sketch keeps the pin map fixed and tests likely 128x64 SPI display
 * controllers with U8g2. Turn the EC11 knob to move the left paddle.
 *
 * One-parameter mode:
 *   Set DISPLAY_DRIVER below and set AUTO_CYCLE_DRIVERS to 0.
 *
 * Auto-probe mode:
 *   Leave AUTO_CYCLE_DRIVERS as 1. The sketch changes driver every 8 seconds.
 *   If graphics appear, note the driver label shown at the top.
 */

#include <Arduino.h>
#include <U8g2lib.h>

#define AUTO_CYCLE_DRIVERS 1

#define DISPLAY_ST7567_JLX12864 0
#define DISPLAY_ST7567_OS12864  1
#define DISPLAY_ST7567_ERC12864 2
#define DISPLAY_ST7565_ZOLEN    3
#define DISPLAY_ST7565_JLX12864 4
#define DISPLAY_UC1701_MINI     5
#define DISPLAY_UC1601_128X64   6
#define DISPLAY_SSD1306_128X64  7
#define DISPLAY_SH1106_128X64   8
#define DISPLAY_SSD1309_128X64  9

#define DISPLAY_DRIVER DISPLAY_ST7567_JLX12864

#define TFT_SCK   12
#define TFT_MOSI  11
#define TFT_DC    17
#define TFT_CS    10
#define TFT_RST   18
#define TFT_BLK   21

#define ENC_A      4
#define ENC_B      5
#define ENC_SW     6
#define KEY0       7

U8G2_ST7567_JLX12864_F_4W_SW_SPI d_st7567_jlx(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_ST7567_OS12864_F_4W_SW_SPI d_st7567_os(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_ST7567_ERC12864_F_4W_SW_SPI d_st7567_erc(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_ST7565_ZOLEN_128X64_F_4W_SW_SPI d_st7565_zolen(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_ST7565_JLX12864_F_4W_SW_SPI d_st7565_jlx(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_UC1701_MINI12864_F_4W_SW_SPI d_uc1701(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_UC1601_128X64_F_4W_SW_SPI d_uc1601(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SSD1306_128X64_NONAME_F_4W_SW_SPI d_ssd1306(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SH1106_128X64_NONAME_F_4W_SW_SPI d_sh1106(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);
U8G2_SSD1309_128X64_NONAME0_F_4W_SW_SPI d_ssd1309(
    U8G2_R0, TFT_SCK, TFT_MOSI, TFT_CS, TFT_DC, TFT_RST);

U8G2 *drivers[] = {
    &d_st7567_jlx,
    &d_st7567_os,
    &d_st7567_erc,
    &d_st7565_zolen,
    &d_st7565_jlx,
    &d_uc1701,
    &d_uc1601,
    &d_ssd1306,
    &d_sh1106,
    &d_ssd1309,
};

const char *driverLabels[] = {
    "ST7567 JLX12864",
    "ST7567 OS12864",
    "ST7567 ERC12864",
    "ST7565 ZOLEN",
    "ST7565 JLX12864",
    "UC1701 MINI12864",
    "UC1601 128X64",
    "SSD1306 128X64",
    "SH1106 128X64",
    "SSD1309 128X64",
};

const int driverCount = sizeof(drivers) / sizeof(drivers[0]);

int driverIndex = DISPLAY_DRIVER;
U8G2 *display = drivers[DISPLAY_DRIVER];

int lastA = HIGH;
int paddleY = 22;
int ballX = 64;
int ballY = 32;
int ballVX = 2;
int ballVY = 1;
int score = 0;
bool swSeen = false;
bool keySeen = false;
uint32_t lastFrameMs = 0;
uint32_t lastDriverSwitchMs = 0;

void resetGame() {
  paddleY = 22;
  ballX = 64;
  ballY = 32;
  ballVX = 2;
  ballVY = 1;
  score = 0;
}

void beginDriver(int index) {
  driverIndex = index;
  display = drivers[driverIndex];
  Serial.printf("Using %s\n", driverLabels[driverIndex]);
  display->begin();
  display->setContrast(255);
  resetGame();
}

void readEncoder() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {
    if (digitalRead(ENC_B) != a) paddleY -= 2;
    else paddleY += 2;
    lastA = a;
  }
  paddleY = constrain(paddleY, 13, 51);
}

void updateGame() {
  ballX += ballVX;
  ballY += ballVY;

  if (ballY <= 13 || ballY >= 62) {
    ballVY = -ballVY;
    ballY += ballVY;
  }

  if (ballX >= 126) {
    ballVX = -ballVX;
    ballX += ballVX;
  }

  if (ballX <= 7) {
    if (ballY >= paddleY - 10 && ballY <= paddleY + 10) {
      ballVX = abs(ballVX);
      score++;
    } else {
      ballX = 64;
      ballY = 32;
      ballVX = 2;
      ballVY = (millis() & 1) ? 1 : -1;
      score = 0;
    }
  }
}

void drawGame() {
  bool psh = digitalRead(ENC_SW) == LOW;
  bool key = digitalRead(KEY0) == LOW;
  if (psh) swSeen = true;
  if (key) keySeen = true;

  display->clearBuffer();
  display->setFont(u8g2_font_5x7_tf);
  display->drawStr(0, 7, driverLabels[driverIndex]);
  display->drawHLine(0, 10, 128);
  display->drawFrame(0, 11, 128, 53);
  display->drawBox(4, paddleY - 10, 3, 20);
  display->drawBox(ballX - 1, ballY - 1, 3, 3);
  display->drawVLine(116, 18, 40);

  char status[32];
  snprintf(status, sizeof(status), "S:%d SW:%c K:%c",
           score, swSeen ? 'Y' : '-', keySeen ? 'Y' : '-');
  display->drawStr(38, 62, status);
  display->sendBuffer();
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) {
    delay(10);
  }

  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_BLK, HIGH);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0, INPUT_PULLUP);
  lastA = digitalRead(ENC_A);

  Serial.println("\n=== Display + encoder Pong test ===");
  Serial.println("Turn encoder = move paddle; SW/KEY0 mark status.");
  beginDriver(driverIndex);
  lastDriverSwitchMs = millis();
}

void loop() {
  readEncoder();

  if (digitalRead(ENC_SW) == LOW || digitalRead(KEY0) == LOW) {
    resetGame();
  }

#if AUTO_CYCLE_DRIVERS
  if (millis() - lastDriverSwitchMs >= 8000) {
    beginDriver((driverIndex + 1) % driverCount);
    lastDriverSwitchMs = millis();
  }
#endif

  if (millis() - lastFrameMs >= 35) {
    lastFrameMs = millis();
    updateGame();
    drawGame();
  }
}
