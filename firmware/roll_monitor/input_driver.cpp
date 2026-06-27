#include <Arduino.h>
#include "input_driver.h"
#include "pins_config.h"

static const uint32_t kDebounceMs = 30;
static const uint32_t kHoldMs = 1500;

static volatile int32_t s_enc_count = 0;
static volatile int32_t s_enc_pending = 0;

static bool s_enc_down = false;
static bool s_key_down = false;

static bool s_enc_hold_sent = false;
static bool s_key_hold_sent = false;

static uint32_t s_enc_edge_ms = 0;
static uint32_t s_key_edge_ms = 0;
static uint32_t s_enc_press_ms = 0;
static uint32_t s_key_press_ms = 0;

static volatile bool s_enc_irq_armed = true;
static volatile bool s_key_irq_armed = true;
static volatile uint32_t s_enc_a_irq_us = 0;
static volatile uint32_t s_enc_irq_us = 0;
static volatile uint32_t s_key_irq_us = 0;

static volatile uint8_t s_enc_press_pending = 0;
static uint8_t s_enc_hold_pending = 0;
static volatile uint8_t s_key_short_pending = 0;
static uint8_t s_key_hold_pending = 0;

static void IRAM_ATTR enc_a_fall_isr(void) {
    uint32_t now_us = micros();
    if (now_us - s_enc_a_irq_us < 1500UL) return;
    s_enc_a_irq_us = now_us;

    if (digitalRead(PIN_ENC_SW) == LOW) {
        s_enc_pending = 0;
        return;
    }

    int8_t delta = (digitalRead(PIN_ENC_B) == HIGH) ? 1 : -1;
    s_enc_count += delta;
    s_enc_pending += delta;
}

static void IRAM_ATTR enc_sw_fall_isr(void) {
    if (!s_enc_irq_armed) return;
    uint32_t now_us = micros();
    if (now_us - s_enc_irq_us < (kDebounceMs * 1000UL)) return;
    s_enc_irq_us = now_us;
    s_enc_irq_armed = false;
    if (s_enc_press_pending < 255) s_enc_press_pending++;
    s_enc_pending = 0;
}

static void IRAM_ATTR key0_fall_isr(void) {
    if (!s_key_irq_armed) return;
    uint32_t now_us = micros();
    if (now_us - s_key_irq_us < (kDebounceMs * 1000UL)) return;
    s_key_irq_us = now_us;
    s_key_irq_armed = false;
    if (s_key_short_pending < 255) s_key_short_pending++;
}

void input_init(void) {
    pinMode(PIN_ENC_A,  INPUT_PULLUP);
    pinMode(PIN_ENC_B,  INPUT_PULLUP);
    pinMode(PIN_ENC_SW, INPUT_PULLUP);
    pinMode(PIN_KEY0,   INPUT_PULLUP);

    s_enc_count = 0;
    s_enc_pending = 0;

    s_enc_down = (digitalRead(PIN_ENC_SW) == LOW);
    s_key_down = (digitalRead(PIN_KEY0) == LOW);

    uint32_t now = millis();
    s_enc_edge_ms = now;
    s_key_edge_ms = now;
    s_enc_press_ms = now;
    s_key_press_ms = now;
    s_enc_hold_sent = false;
    s_key_hold_sent = false;

    s_enc_press_pending = 0;
    s_enc_hold_pending = 0;
    s_key_short_pending = 0;
    s_key_hold_pending = 0;
    s_enc_irq_armed = !s_enc_down;
    s_key_irq_armed = !s_key_down;
    s_enc_a_irq_us = micros();
    s_enc_irq_us = s_enc_a_irq_us;
    s_key_irq_us = s_enc_irq_us;

    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), enc_a_fall_isr, FALLING);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_SW), enc_sw_fall_isr, FALLING);
    attachInterrupt(digitalPinToInterrupt(PIN_KEY0), key0_fall_isr, FALLING);
}

static void poll_buttons(uint32_t now_ms) {
    bool enc_now = (digitalRead(PIN_ENC_SW) == LOW);
    if (enc_now != s_enc_down && now_ms - s_enc_edge_ms > kDebounceMs) {
        s_enc_edge_ms = now_ms;
        s_enc_down = enc_now;
        if (enc_now) {
            s_enc_press_ms = now_ms;
            s_enc_hold_sent = false;
            s_enc_pending = 0;  // Pressing the knob can mechanically disturb A/B.
        } else {
            s_enc_hold_sent = false;
            s_enc_irq_armed = true;
        }
    }

    bool key_now = (digitalRead(PIN_KEY0) == LOW);
    if (key_now != s_key_down && now_ms - s_key_edge_ms > kDebounceMs) {
        s_key_edge_ms = now_ms;
        s_key_down = key_now;
        if (key_now) {
            s_key_press_ms = now_ms;
            s_key_hold_sent = false;
        } else {
            s_key_hold_sent = false;
            s_key_irq_armed = true;
        }
    }

    if (s_enc_down && !s_enc_hold_sent && now_ms - s_enc_press_ms >= kHoldMs) {
        s_enc_hold_sent = true;
        s_enc_hold_pending++;
        s_enc_pending = 0;
    }
    if (s_key_down && !s_key_hold_sent && now_ms - s_key_press_ms >= kHoldMs) {
        s_key_hold_sent = true;
        s_key_hold_pending++;
    }
}

input_event_t input_poll(uint32_t now_ms) {
    poll_buttons(now_ms);

    noInterrupts();
    bool enc_press = (s_enc_press_pending > 0);
    if (enc_press) s_enc_press_pending--;
    bool key_press = (s_key_short_pending > 0);
    if (key_press) s_key_short_pending--;
    int32_t enc_delta = s_enc_pending;
    if (enc_delta > 0) s_enc_pending--;
    else if (enc_delta < 0) s_enc_pending++;
    interrupts();

    if (enc_press) {
        return INPUT_PRESS;
    }
    if (key_press) {
        return INPUT_KEY_SHORT;
    }
    if (s_enc_hold_pending > 0) {
        s_enc_hold_pending--;
        return INPUT_HOLD;
    }
    if (s_key_hold_pending > 0) {
        s_key_hold_pending--;
        return INPUT_KEY_HOLD;
    }

    if (s_enc_down) {
        s_enc_pending = 0;
        return INPUT_NONE;
    }

    if (enc_delta > 0) {
        return INPUT_TURN_CW;
    }
    if (enc_delta < 0) {
        return INPUT_TURN_CCW;
    }

    return INPUT_NONE;
}

int32_t input_encoder_count(void) {
    noInterrupts();
    int32_t count = s_enc_count;
    interrupts();
    return count;
}

bool input_encoder_pressed(void) {
    return s_enc_down;
}

bool input_key_pressed(void) {
    return s_key_down;
}
