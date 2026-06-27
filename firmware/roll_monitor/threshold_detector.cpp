// Threshold detector: NORMAL / WARNING / DANGER with ±2° hysteresis.
// Transitions UP are immediate; transitions DOWN require dropping below
// (current threshold − HYST) on BOTH axes before stepping down one level.
// Events open on first entry to WARNING/DANGER and close on return to NORMAL
// (minimum 1 s duration; shorter events are discarded).
#include <Arduino.h>
#include <math.h>
#include "threshold_detector.h"
#include "config.h"

static status_t  s_status    = ST_NORMAL;
static event_t   s_evt;
static bool      s_evt_ready = false;
static uint32_t  s_event_id  = 0;

static status_t raw_level(float roll_abs, float pitch_abs, const config_t* c) {
    if (roll_abs >= c->roll_danger || pitch_abs >= c->pitch_danger) return ST_DANGER;
    if (roll_abs >= c->roll_warn   || pitch_abs >= c->pitch_warn)   return ST_WARNING;
    return ST_NORMAL;
}

status_t threshold_eval(const attitude_t* a, const config_t* c) {
    float roll  = fabsf(a->roll_deg);
    float pitch = fabsf(a->pitch_deg);
    float hyst  = CFG_THRESHOLD_HYST_DEG;

    status_t target = raw_level(roll, pitch, c);
    status_t next   = s_status;

    if (target > s_status) {
        next = target;   // escalate immediately
    } else if (target < s_status) {
        // Step down one level only when BOTH axes clear their threshold band
        if (s_status == ST_DANGER) {
            if (roll  < c->roll_danger  - hyst &&
                pitch < c->pitch_danger - hyst)
                next = ST_WARNING;
        } else if (s_status == ST_WARNING) {
            if (roll  < c->roll_warn  - hyst &&
                pitch < c->pitch_warn - hyst)
                next = ST_NORMAL;
        }
    }

    // --- Event open ---
    if (s_status == ST_NORMAL && next != ST_NORMAL) {
        s_evt.event_id  = ++s_event_id;
        s_evt.start_ms  = a->t_ms;
        s_evt.end_ms    = 0;
        s_evt.max_roll  = a->roll_deg;
        s_evt.max_pitch = a->pitch_deg;
        s_evt.roll_thr  = c->roll_warn;
        s_evt.pitch_thr = c->pitch_warn;
        s_evt.type      = EV_COMBINED;
        s_evt.status    = next;
        s_evt.active    = true;
        s_evt_ready     = false;
    }

    // --- Event peak tracking ---
    if (s_evt.active) {
        if (fabsf(a->roll_deg)  > fabsf(s_evt.max_roll))  s_evt.max_roll  = a->roll_deg;
        if (fabsf(a->pitch_deg) > fabsf(s_evt.max_pitch)) s_evt.max_pitch = a->pitch_deg;
        s_evt.status = next;
    }

    // --- Event close ---
    if (next == ST_NORMAL && s_status != ST_NORMAL && s_evt.active) {
        s_evt.end_ms = a->t_ms;
        s_evt.active = false;
        if (s_evt.end_ms - s_evt.start_ms >= 1000) {
            s_evt_ready = true;          // long enough to log
        }
        // Events < 1 s are silently discarded
    }

    s_status = next;
    return s_status;
}

bool event_poll(event_t* out) {
    if (!s_evt_ready) return false;
    *out        = s_evt;
    s_evt_ready = false;
    return true;
}

uint32_t event_active_id(void) {
    return s_evt.active ? s_evt.event_id : 0;
}
