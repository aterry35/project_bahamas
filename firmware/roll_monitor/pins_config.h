#pragma once

// I²C bus — shared by OLED SSD1306 + MPU-6050
#define PIN_I2C_SDA       11
#define PIN_I2C_SCL       12
#define I2C_CLOCK_HZ      100000UL  // POC wiring is more reliable at standard-mode I2C

// OLED SSD1306 128×64
#define OLED_I2C_ADDR     0x3C

// MPU-6050 IMU
#define MPU_I2C_ADDR      0x68      // AD0 → GND
#define MPU_I2C_ADDR_ALT  0x69      // AD0 → 3V3 (fallback)

// Encoder EC11
#define PIN_ENC_A         4         // TRA / CLK
#define PIN_ENC_B         5         // TRB / DT
#define PIN_ENC_SW        6         // PSH — knob press, LOW = pressed

// KEY0 button
#define PIN_KEY0          7         // LOW = pressed

// microSD — dedicated FSPI bus
#define PIN_SD_SCK        13
#define PIN_SD_MOSI       14
#define PIN_SD_MISO       15
#define PIN_SD_CS         10

// Status LEDs (active-high, 330 Ω series → LED → GND)
#define PIN_LED_GREEN     38
#define PIN_LED_YELLOW    39
#define PIN_LED_RED       40

// Buzzer — active-LOW module: LOW = sound, HIGH = silent
#define PIN_BUZZER        41

// Battery ADC (optional — voltage divider ÷2, not wired in V1)
#define PIN_BATT_ADC      2

// DS3231 RTC — future, Wire1 (separate bus avoids 0x68 clash with MPU)
#define PIN_RTC_SDA       8
#define PIN_RTC_SCL       9
