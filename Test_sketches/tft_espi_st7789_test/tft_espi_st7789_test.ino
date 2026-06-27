
/*
 * ST7789 + EC11 Tempest Arcade Engine
 * Hardwired Trace Layout Verified via Reviewer Diagram
 */

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// --- ROTARY ARCADE PIN DEFINITIONS ---
#define ENC_A      4
#define ENC_B      5
#define ENC_SW     25  // Shifted away from display lines if needed
#define KEY0       26

// --- HARDWARE INITIALIZATION PROFILE ---
class LGFX_RotaryArcade : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789  _panel_instance;
  lgfx::Bus_SPI       _bus_instance;
  lgfx::Light_PWM     _light_instance;

public:
  LGFX_RotaryArcade() {
    { // 1. Configure SPI Bus Settings from Schematic
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;     // Native S3 secondary SPI peripheral bus
      cfg.spi_mode = 3;             // ST7789 panels prefer Mode 3
      cfg.freq_write = 20000000;    // Stable 20MHz clock speed baseline
      cfg.freq_read  = 16000000;
      cfg.pin_sclk = 12;            // Hardwired SCL ➔ GPIO 12
      cfg.pin_mosi = 11;            // Hardwired SDA ➔ GPIO 11
      cfg.pin_miso = -1;            // Unused
      cfg.pin_dc   = 6;             // Hardwired DC ➔ GPIO 6
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    { // 2. Configure Display Panel Parameters
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = 10;    // Hardwired CS ➔ GPIO 10
      cfg.pin_rst          = 7;     // Hardwired RES ➔ GPIO 7
      cfg.panel_width      = 240;   // Match physical geometry
      cfg.panel_height     = 320;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.invert           = true;  // Explicitly enabled matching "Invert ON" screen
      cfg.rgb_order        = true;  // True = BGR (fixes crazy inverted colors)
      _panel_instance.config(cfg);
    }

    { // 3. Configure Backlight PWM
      auto cfg = _light_instance.config();
      cfg.pin_bl = 21;              // BLK ➔ GPIO 21
      cfg.freq   = 44100;           
      cfg.pwm_channel = 7;          
      cfg.invert = false;           // HIGH = On
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }

    setPanel(&_panel_instance);
  }
};

LGFX_RotaryArcade tft;

// --- GAME LOGIC STATE MACHINE ---
volatile long encCount = 0;
volatile int lastA = HIGH;
long lastPosition = 0;

void IRAM_ATTR readEncoderISR() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {
    if (digitalRead(ENC_B) != a) encCount++;
    else encCount--;
    lastA = a;
  }
}

// --- ARCADE DRAW UTILITIES ---
void drawMenuScreen() {
  tft.fillScreen(TFT_BLACK);
  
  // Header Banner
  tft.fillRect(0, 0, 320, 40, TFT_BLUE);
  tft.setTextColor(TFT_YELLOW);
  tft.setTextSize(2);
  tft.setCursor(65, 12);
  tft.print("ROTARY ARCADE");
  
  // Interactive Vector Circle mimicking Tempest layout
  int centerX = 160;
  int centerY = 140;
  int radius = 50;
  tft.drawCircle(centerX, centerY, radius, TFT_GREEN);
  
  // Render Dynamic Encoder Vector line positions based on turn parameters
  float angle = encCount * 0.1; 
  int lineX = centerX + (radius * cos(angle));
  int lineY = centerY + (radius * sin(angle));
  tft.drawLine(centerX, centerY, lineX, lineY, TFT_RED);

  // Status Metrics Panel
  tft.fillRect(0, 210, 320, 30, TFT_NAVY);
  tft.setTextColor(TFT_WHITE);
  tft.setTextSize(1);
  tft.setCursor(10, 220);
  tft.printf("Knob Tracking Vectors: %ld", encCount);
}

void setup() {
  Serial.begin(115200);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  lastA = digitalRead(ENC_A);

  attachInterrupt(digitalPinToInterrupt(ENC_A), readEncoderISR, CHANGE);

  Serial.println("Initializing LovyanGFX panel instances on schematic traces...");

  // Wake up LovyanGFX engine
  tft.init();
  tft.setRotation(1);     // Landscape mode
  tft.setBrightness(255); // Full backlight drive
  
  drawMenuScreen();
}

void loop() {
  if (encCount != lastPosition) {
    lastPosition = encCount;
    drawMenuScreen();
  }
  delay(16); // ~60 FPS frame timing
}