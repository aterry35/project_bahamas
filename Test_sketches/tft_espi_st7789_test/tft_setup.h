// TFT_eSPI local setup for the EC11 + ST7789 display board.
// This file is auto-included by TFT_eSPI when it is present in the sketch folder.

#define USER_SETUP_ID 7101

#define ST7789_DRIVER

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// Product-page note: this module needs BGR colour ordering.
#define TFT_RGB_ORDER TFT_BGR

// Try the standard ST7789 address offset used by many 240x320 modules.
#define CGRAM_OFFSET

// Safe ESP32-S3-N16R8 wiring. Avoid GPIO11/12 because Octal PSRAM uses them.
#define TFT_MOSI 17
#define TFT_SCLK 18
#define TFT_MISO -1
#define TFT_CS   10
#define TFT_DC   42
#define TFT_RST  41
#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_GFXFF
#define SMOOTH_FONT

// Conservative for jumper-wire bring-up. Increase after the display is proven.
#define SPI_FREQUENCY 10000000
