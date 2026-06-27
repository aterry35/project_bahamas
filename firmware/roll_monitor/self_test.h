#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool     oled_ok;       // always true if this page is rendering
    bool     imu_ok;
    float    roll_deg;
    float    pitch_deg;
    bool     sd_ok;
    uint32_t sd_size_mb;
    int32_t  enc_count;
    bool     enc_sw;        // knob pressed
    bool     key0;
    char     i2c_str[12];  // "3C 68" (devices that ACK'd)
} selftest_t;
