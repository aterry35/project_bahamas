#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    ST_NORMAL     = 0,
    ST_WARNING    = 1,
    ST_DANGER     = 2,
    ST_SENSOR_ERR = 3
} status_t;

typedef struct {
    float    ax, ay, az;    // g  (±2 g range, 16384 LSB/g)
    float    gx, gy, gz;    // deg/s (±250 dps, 131 LSB/dps)
    uint32_t t_ms;          // millis() timestamp
    bool     ok;
} imu_raw_t;

typedef struct {
    float    accel_bias[3]; // g   (not computed in V1, zeroed)
    float    gyro_bias[3];  // dps (averaged from still samples)
    float    accel_scale[3];
    float    zero_roll_deg;
    float    zero_pitch_deg;
    uint32_t crc;
} cal_t;

typedef struct {
    float    roll_deg, pitch_deg;
    float    roll_rate_dps, pitch_rate_dps;
    uint32_t t_ms;
} attitude_t;

typedef struct {
    float roll_period_s;   // 0 = below amplitude gate (n/a)
    float pitch_period_s;
} period_t;

// RTC status — carried by every timestamp
typedef enum {
    RTC_OK      = 0,
    RTC_NO_RTC  = 1,
    RTC_INVALID = 2
} rtc_status_t;

typedef struct {
    char         iso[20];      // "YYYY-MM-DDTHH:MM:SS"
    char         date[11];     // "YYYY-MM-DD"
    char         time_str[9];  // "HH:MM:SS"
    uint32_t     epoch;
    rtc_status_t rtc_status;
} timestamp_t;

typedef enum {
    EV_ROLL_WARN    = 0,
    EV_ROLL_DANGER  = 1,
    EV_PITCH_WARN   = 2,
    EV_PITCH_DANGER = 3,
    EV_COMBINED     = 4
} event_type_t;

typedef struct {
    uint32_t     event_id;
    uint32_t     start_ms, end_ms;
    float        max_roll, max_pitch;
    float        roll_thr, pitch_thr;
    event_type_t type;
    status_t     status;
    bool         active;
} event_t;

typedef struct {
    char     date[11];               // "YYYY-MM-DD" or "0000-00-00" if no RTC
    uint32_t total_runtime_min;
    float    max_roll_deg;
    float    max_pitch_deg;
    float    avg_roll_deg;
    float    avg_pitch_deg;
    float    max_roll_period_sec;
    float    max_pitch_period_sec;
    uint16_t total_warning_events;
    uint16_t total_danger_events;
    float    battery_min_v;          // 0.0 when not wired
    float    battery_max_v;
} daily_summary_t;

typedef struct {
    float    roll_warn,  roll_danger;
    float    pitch_warn, pitch_danger;
    uint8_t  contrast;          // 0–255 (OLED, replaces brightness for V1)
    bool     buzzer_on;
    bool     logging_on;
    uint8_t  log_rate_hz;       // 1, 5, or 10
    float    comp_alpha;        // complementary filter weight (default 0.98)
    uint32_t crc;
} config_t;
