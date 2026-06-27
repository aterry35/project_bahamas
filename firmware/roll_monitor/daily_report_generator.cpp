#include <math.h>
#include <string.h>
#include "daily_report_generator.h"

static daily_summary_t s_acc = {};
static double          s_sum_roll  = 0.0;
static double          s_sum_pitch = 0.0;
static uint32_t        s_samples   = 0;
static uint32_t        s_tick_ms   = 0;  // millis() at last daily_update call

void daily_init(const char* date) {
    memset(&s_acc, 0, sizeof(s_acc));
    strncpy(s_acc.date, date, sizeof(s_acc.date) - 1);
    s_acc.battery_min_v = 9999.0f;  // sentinel: overwritten on first update
    s_acc.battery_max_v = 0.0f;
    s_sum_roll  = 0.0;
    s_sum_pitch = 0.0;
    s_samples   = 0;
    s_tick_ms   = 0;
}

void daily_update(const attitude_t* att, const period_t* per,
                  bool is_warn_event, bool is_danger_event) {
    float roll  = fabsf(att->roll_deg);
    float pitch = fabsf(att->pitch_deg);

    if (roll  > s_acc.max_roll_deg)  s_acc.max_roll_deg  = roll;
    if (pitch > s_acc.max_pitch_deg) s_acc.max_pitch_deg = pitch;

    s_sum_roll  += (double)roll;
    s_sum_pitch += (double)pitch;
    s_samples++;

    if (per->roll_period_s > s_acc.max_roll_period_sec)
        s_acc.max_roll_period_sec = per->roll_period_s;
    if (per->pitch_period_s > s_acc.max_pitch_period_sec)
        s_acc.max_pitch_period_sec = per->pitch_period_s;

    if (is_warn_event)   s_acc.total_warning_events++;
    if (is_danger_event) s_acc.total_danger_events++;

    // Runtime: count elapsed minutes from first update
    uint32_t now = att->t_ms;
    if (s_tick_ms == 0) s_tick_ms = now;
    s_acc.total_runtime_min = (now - s_tick_ms) / 60000;
}

void daily_get_summary(daily_summary_t* out) {
    *out = s_acc;
    if (s_samples > 0) {
        out->avg_roll_deg  = (float)(s_sum_roll  / s_samples);
        out->avg_pitch_deg = (float)(s_sum_pitch / s_samples);
    }
    // Battery not wired in V1
    if (out->battery_min_v > 9000.0f) {
        out->battery_min_v = 0.0f;
        out->battery_max_v = 0.0f;
    }
}
