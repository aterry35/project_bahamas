// Complementary filter: gyro integrates attitude, accel corrects long-term drift
// alpha ≈ 0.98 keeps gyro dominant (rejects linear-acceleration spikes)
#include <Arduino.h>
#include <math.h>
#include "sensor_fusion_filter.h"

static float s_alpha = 0.98f;
static float s_roll  = 0.0f;
static float s_pitch = 0.0f;

void fusion_init(float alpha) {
    s_alpha = alpha;
    s_roll  = 0.0f;
    s_pitch = 0.0f;
}

void fusion_update(const imu_raw_t* s, float dt_s, attitude_t* out) {
    // Clamp dt to sensible range (guards first tick and missed ticks)
    if (dt_s < 0.001f) dt_s = 0.001f;
    if (dt_s > 0.050f) dt_s = 0.050f;

    float accel_roll  = atan2f(s->ay, s->az) * 57.2958f;
    float accel_pitch = atan2f(-s->ax, sqrtf(s->ay * s->ay + s->az * s->az)) * 57.2958f;

    s_roll  = s_alpha * (s_roll  + s->gx * dt_s) + (1.0f - s_alpha) * accel_roll;
    s_pitch = s_alpha * (s_pitch + s->gy * dt_s) + (1.0f - s_alpha) * accel_pitch;

    out->roll_deg       = s_roll;
    out->pitch_deg      = s_pitch;
    out->roll_rate_dps  = s->gx;
    out->pitch_rate_dps = s->gy;
    out->t_ms           = s->t_ms;
}

void fusion_reset(const imu_raw_t* seed) {
    s_roll  = atan2f(seed->ay, seed->az) * 57.2958f;
    s_pitch = atan2f(-seed->ax, sqrtf(seed->ay * seed->ay + seed->az * seed->az)) * 57.2958f;
}
