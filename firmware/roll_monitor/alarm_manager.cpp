// Alarm manager: drives status LEDs (38/39/40, active-HIGH) and buzzer (41, active-LOW).
// Danger blink 4 Hz, Warning blink 1 Hz; buzzer on during DANGER until KEY0 ack.
// Ack silences buzzer but LED persists until status drops (hysteresis handled upstream).
#include <Arduino.h>
#include "alarm_manager.h"
#include "pins_config.h"

static status_t  s_status      = ST_NORMAL;
static bool      s_acked       = false;
static bool      s_sweep       = false;
static bool      s_buzzer_enabled = true;
static uint32_t  s_sweep_start = 0;

static void leds(bool g, bool y, bool r) {
    digitalWrite(PIN_LED_GREEN,  g ? HIGH : LOW);
    digitalWrite(PIN_LED_YELLOW, y ? HIGH : LOW);
    digitalWrite(PIN_LED_RED,    r ? HIGH : LOW);
}

// Active-low buzzer: LOW = sound, HIGH = silent (confirmed from golden sketch)
static void buzzer(bool on) {
    digitalWrite(PIN_BUZZER, on ? LOW : HIGH);
}

void alarm_init(void) {
    pinMode(PIN_LED_GREEN,  OUTPUT);
    pinMode(PIN_LED_YELLOW, OUTPUT);
    pinMode(PIN_LED_RED,    OUTPUT);
    pinMode(PIN_BUZZER,     OUTPUT);
    leds(false, false, false);
    buzzer(false);
}

void alarm_set(status_t s) {
    if (s != s_status) {
        s_status = s;
        s_acked  = false;  // level change resets acknowledge
    }
}

void alarm_set_buzzer_enabled(bool enabled) {
    s_buzzer_enabled = enabled;
    if (!s_buzzer_enabled) buzzer(false);
}

void alarm_ack(void) {
    s_acked = true;
    buzzer(false);
    Serial.println("Alarm acknowledged");
}

void alarm_selftest_start(void) {
    s_sweep       = true;
    s_sweep_start = millis();
}

void alarm_tick(uint32_t now_ms) {
    // Self-test LED/buzzer sweep takes priority: G→Y→R→buzz over ~900 ms
    if (s_sweep) {
        uint32_t e = now_ms - s_sweep_start;
        if      (e < 200) { leds(true,  false, false); buzzer(false); }
        else if (e < 400) { leds(false, true,  false); buzzer(false); }
        else if (e < 600) { leds(false, false, true);  buzzer(false); }
        else if (e < 900) { leds(false, false, false); buzzer(true);  }
        else              { leds(false, false, false);  buzzer(false); s_sweep = false; }
        return;
    }

    switch (s_status) {

        case ST_NORMAL:
            leds(true, false, false);
            buzzer(false);
            s_acked = false;
            break;

        case ST_WARNING:
            // Yellow LED slow blink ~1 Hz
            leds(false, (now_ms / 500) % 2, false);
            buzzer(false);
            break;

        case ST_DANGER:
            // Red LED fast blink ~4 Hz
            leds(false, false, (now_ms / 125) % 2);
            buzzer(s_buzzer_enabled && !s_acked);
            break;

        case ST_SENSOR_ERR:
            leds(false, false, (now_ms / 200) % 2);
            buzzer(false);
            break;
    }
}

bool alarm_active(void) {
    return s_status != ST_NORMAL;
}

status_t alarm_status(void) {
    return s_status;
}
