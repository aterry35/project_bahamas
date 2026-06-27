// Oscillation period via upward zero-crossing timing (SDD §11.2).
// Hysteresis ±0.5° debounces noise near zero; 1° amplitude gate suppresses
// very small oscillations. Rolling mean over 8 crossings; period set to 0
// when no crossing seen for > CFG_PERIOD_MAX_S seconds.
#include <Arduino.h>
#include <string.h>
#include <math.h>
#include "period_calculation.h"
#include "config.h"

struct CrossTracker {
    uint32_t cross_t[CFG_PERIOD_WINDOW];
    uint8_t  count;
    bool     above_hyst;
    float    peak;          // max |angle| accumulated since last crossing reset
    float    period_s;
    uint32_t last_cross_ms;
};

static CrossTracker s_roll;
static CrossTracker s_pitch;

static void tracker_reset(CrossTracker* t) {
    memset(t, 0, sizeof(*t));
}

static void tracker_update(CrossTracker* t, float val, uint32_t t_ms) {
    float abs_val = fabsf(val);
    if (abs_val > t->peak) t->peak = abs_val;

    // While above the positive band, wait to drop below negative band first
    if (t->above_hyst) {
        if (val < -CFG_PERIOD_HYST_DEG) t->above_hyst = false;
        return;
    }

    // Below or inside band — wait for a true upward crossing
    if (val <= CFG_PERIOD_HYST_DEG) return;

    // Rising crossing detected — always advance hysteresis state
    t->above_hyst = true;
    float cycle_peak = t->peak;
    t->peak = 0.0f;  // reset for next cycle

    // Amplitude gate: ignore crossings from tiny oscillations
    if (cycle_peak < CFG_PERIOD_AMP_GATE_DEG) return;

    // Store crossing timestamp
    t->last_cross_ms = t_ms;
    if (t->count < CFG_PERIOD_WINDOW) {
        t->cross_t[t->count] = t_ms;
        t->count++;
    } else {
        memmove(t->cross_t, t->cross_t + 1,
                (CFG_PERIOD_WINDOW - 1) * sizeof(uint32_t));
        t->cross_t[CFG_PERIOD_WINDOW - 1] = t_ms;
    }

    // Compute mean interval over all stored crossings
    if (t->count >= 2) {
        double sum = 0.0;
        for (uint8_t i = 1; i < t->count; i++) {
            sum += (t->cross_t[i] - t->cross_t[i - 1]) * 0.001;
        }
        float candidate = (float)(sum / (t->count - 1));
        if (candidate >= CFG_PERIOD_MIN_S && candidate <= CFG_PERIOD_MAX_S) {
            t->period_s = candidate;
        }
    }
}

void period_update(float roll_deg, float pitch_deg, uint32_t t_ms) {
    tracker_update(&s_roll,  roll_deg,  t_ms);
    tracker_update(&s_pitch, pitch_deg, t_ms);
}

period_t period_get(void) {
    period_t p = {0.0f, 0.0f};
    uint32_t now         = millis();
    uint32_t timeout_ms  = (uint32_t)(CFG_PERIOD_MAX_S * 1000.0f);

    if (s_roll.count  >= 2 && (now - s_roll.last_cross_ms)  < timeout_ms)
        p.roll_period_s  = s_roll.period_s;
    if (s_pitch.count >= 2 && (now - s_pitch.last_cross_ms) < timeout_ms)
        p.pitch_period_s = s_pitch.period_s;
    return p;
}

void period_reset(void) {
    tracker_reset(&s_roll);
    tracker_reset(&s_pitch);
}
