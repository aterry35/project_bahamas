#pragma once

// --- Sensor fusion ---
#define CFG_COMP_ALPHA          0.98f   // complementary filter gyro weight
#define CFG_SAMPLE_RATE_HZ      100
#define CFG_DISPLAY_RATE_HZ     10
#define CFG_LOG_RATE_HZ         1
#define CFG_INPUT_POLL_RATE_HZ  200

// Pre-computed periods (ms)
#define CFG_SAMPLE_MS    (1000 / CFG_SAMPLE_RATE_HZ)    // 10
#define CFG_DISPLAY_MS   (1000 / CFG_DISPLAY_RATE_HZ)   // 100
#define CFG_LOG_MS       (1000 / CFG_LOG_RATE_HZ)       // 1000

// --- Default thresholds (degrees) ---
#define CFG_ROLL_WARN_DEG       15.0f
#define CFG_ROLL_DANGER_DEG     25.0f
#define CFG_PITCH_WARN_DEG       5.0f
#define CFG_PITCH_DANGER_DEG     8.0f

// Threshold hysteresis band
#define CFG_THRESHOLD_HYST_DEG   2.0f

// --- Period detection ---
#define CFG_PERIOD_HYST_DEG      0.5f   // zero-crossing band
#define CFG_PERIOD_AMP_GATE_DEG  1.0f   // min peak amplitude to run detector
#define CFG_PERIOD_MIN_S         1.0f
#define CFG_PERIOD_MAX_S        60.0f
#define CFG_PERIOD_WINDOW        8      // rolling mean over N crossings

// --- Calibration ---
#define CFG_GYRO_CAL_SAMPLES    200     // at 100 Hz → 2 s still period

// --- OLED contrast presets ---
#define CFG_CONTRAST_LOW         40
#define CFG_CONTRAST_MED        128
#define CFG_CONTRAST_HIGH       255
#define CFG_CONTRAST_DEFAULT    CFG_CONTRAST_HIGH

// --- SD SPI speed ---
#define CFG_SD_SPEED_HZ    10000000UL   // 10 MHz
