// SSD1306 128x64 OLED via U8g2 hardware I2C (SDA=11, SCL=12).
// Layout per UI_Design_OLED_v1.md §5A (Simple Home)
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <stdio.h>
#include <string.h>
#include "display_driver.h"
#include "pins_config.h"
#include "config.h"
#include "version.h"

// Constructor: (rotation, reset_pin, clock_pin, data_pin)
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C g_u8g2(
    U8G2_R0, U8X8_PIN_NONE, PIN_I2C_SCL, PIN_I2C_SDA);

enum DisplayScreen : uint8_t {
    DISP_SCREEN_NONE = 0,
    DISP_SCREEN_BOOT,
    DISP_SCREEN_HOME_SIMPLE,
    DISP_SCREEN_HOME_FULL,
    DISP_SCREEN_SELF_TEST,
    DISP_SCREEN_MENU,
    DISP_SCREEN_EDIT,
    DISP_SCREEN_CALIBRATE,
    DISP_SCREEN_ALARM
};

static bool          s_ok            = false;
static uint32_t      s_last_frame_us = 0;
static uint32_t      s_fail_count    = 0;
static uint32_t      s_last_full_ms  = 0;
static uint8_t       s_contrast      = CFG_CONTRAST_DEFAULT;
static DisplayScreen s_screen        = DISP_SCREEN_NONE;
static status_t      s_last_status   = ST_SENSOR_ERR;
static uint32_t      s_last_top_s    = UINT32_MAX;
static char          s_last_header_right[18] = "";
static uint32_t      s_last_self_ms  = 0;
static uint32_t      s_last_menu_ms  = 0;
static uint8_t       s_last_menu_sel = 255;

static const uint32_t kHomeFullRefreshMs = 3000;
static const uint32_t kMenuRefreshMs = 250;

static void display_configure_bus(void) {
    Wire.setClock(I2C_CLOCK_HZ);
    Wire.setTimeOut(50);
    g_u8g2.setBusClock(I2C_CLOCK_HZ);
    g_u8g2.setI2CAddress(OLED_I2C_ADDR << 1);
}

static bool display_probe(void) {
    Wire.beginTransmission(OLED_I2C_ADDR);
    return Wire.endTransmission() == 0;
}

static bool finish_frame_full(void) {
    uint32_t t0 = micros();
    g_u8g2.setPowerSave(0);
    g_u8g2.sendBuffer();
    s_last_frame_us = micros() - t0;
    s_last_full_ms = millis();
    s_ok = display_probe();
    if (!s_ok) s_fail_count++;
    return s_ok;
}

static bool finish_frame_area(uint8_t tx, uint8_t ty, uint8_t tw, uint8_t th) {
    uint32_t t0 = micros();
    g_u8g2.updateDisplayArea(tx, ty, tw, th);
    s_last_frame_us += micros() - t0;
    s_ok = display_probe();
    if (!s_ok) s_fail_count++;
    return s_ok;
}

// Release a stuck I2C slave by manually clocking SCL and issuing a STOP.
// This uses open-drain behavior by only driving pins low and otherwise
// returning them to input-pullup.
static void display_reset_i2c_bus(void) {
    Wire.end();
    delay(2);

    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    delayMicroseconds(10);

    for (uint8_t i = 0; i < 18 && digitalRead(PIN_I2C_SDA) == LOW; i++) {
        pinMode(PIN_I2C_SCL, OUTPUT);
        digitalWrite(PIN_I2C_SCL, LOW);
        delayMicroseconds(6);
        pinMode(PIN_I2C_SCL, INPUT_PULLUP);
        delayMicroseconds(6);
    }

    // STOP: SDA low while SCL high, then release SDA high.
    pinMode(PIN_I2C_SDA, OUTPUT);
    digitalWrite(PIN_I2C_SDA, LOW);
    delayMicroseconds(6);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    delayMicroseconds(6);
    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    delayMicroseconds(10);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    display_configure_bus();
}

bool display_init(void) {
    display_configure_bus();
    g_u8g2.begin();
    g_u8g2.setPowerSave(0);
    g_u8g2.setContrast(s_contrast);
    g_u8g2.clearBuffer();
    s_screen = DISP_SCREEN_NONE;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    s_last_frame_us = 0;
    s_fail_count = 0;
    s_ok = finish_frame_full();
    Serial.printf("OLED init %s, frame=%lu us\n",
                  s_ok ? "OK" : "FAIL",
                  (unsigned long)s_last_frame_us);
    return s_ok;
}

// Re-init after a Wire bus reset — clears the SSD1306 state machine and
// sends the full init sequence so the next frame lands in the right rows.
bool display_recover(void) {
    Serial.println("OLED recover");
    display_reset_i2c_bus();
    g_u8g2.begin();          // re-sends the full controller init sequence
    g_u8g2.setPowerSave(0);
    g_u8g2.setContrast(s_contrast);
    g_u8g2.clearBuffer();
    s_screen = DISP_SCREEN_NONE;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    s_last_frame_us = 0;
    s_ok = finish_frame_full();
    Serial.printf("OLED recover %s, frame=%lu us, fail_count=%lu\n",
                  s_ok ? "OK" : "FAIL",
                  (unsigned long)s_last_frame_us,
                  (unsigned long)s_fail_count);
    return s_ok;
}

bool display_is_ok(void) {
    return s_ok;
}

uint32_t display_last_frame_us(void) {
    return s_last_frame_us;
}

uint32_t display_fail_count(void) {
    return s_fail_count;
}

void display_set_contrast(uint8_t contrast) {
    s_contrast = contrast;
    g_u8g2.setPowerSave(0);
    g_u8g2.setContrast(contrast);
}

// Boot/progress screen — shown during setup() initialisation steps
// Yellow strip (rows 0-15): product name
// Blue area (rows 16-63): version, message, progress bar
bool display_boot_progress(const char* msg, uint8_t pct) {
    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);

    // Yellow strip
    g_u8g2.drawStr(2, 11, "Roll/Pitch Monitor");

    // Blue area
    g_u8g2.drawStr(2, 23, FW_VERSION);
    g_u8g2.drawStr(2, 38, msg);

    // Progress bar
    g_u8g2.drawFrame(2, 44, 124, 8);
    uint8_t fill = (uint8_t)((uint16_t)pct * 120 / 100);
    if (fill > 0) g_u8g2.drawBox(4, 46, fill, 4);

    s_screen = DISP_SCREEN_BOOT;
    return finish_frame_full();
}

// Simple Home screen (UI §5A):
//   Yellow strip: date (left) + uptime clock (right)
//   Blue area:    ROLL value (large) + PITCH value (large)
// No RTC in V1 → date shows dashes, time shows millis uptime
static const char* status_str(status_t s) {
    switch (s) {
        case ST_WARNING:    return "WARNING";
        case ST_DANGER:     return "DANGER";
        case ST_SENSOR_ERR: return "SENSOR ERR";
        default:            return "NORMAL";
    }
}

bool display_simple_home(const attitude_t* att, status_t status,
                         const char* header_right) {
    char buf[24];
    uint32_t secs = millis() / 1000;
    const char* right = (header_right && header_right[0]) ? header_right : nullptr;
    bool first_home = (s_screen != DISP_SCREEN_HOME_SIMPLE);
    bool force_full = first_home || (millis() - s_last_full_ms > kHomeFullRefreshMs);
    bool top_changed = first_home || status != s_last_status ||
                       (!right && secs != s_last_top_s) ||
                       (right && strncmp(right, s_last_header_right,
                                         sizeof(s_last_header_right)) != 0);

    g_u8g2.clearBuffer();

    // --- Yellow strip (rows 0-15): status word left, uptime clock right ---
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 12, status_str(status));

    if (right) {
        snprintf(buf, sizeof(buf), "%s", right);
    } else {
        snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
                 (unsigned)(secs / 3600) % 24,
                 (unsigned)(secs % 3600) / 60,
                 (unsigned)(secs % 60));
    }
    uint8_t tw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - tw - 2, 12, buf);

    // --- Blue area (rows 16-63) ---
    // ROLL — label at (2, 30) small font, value right-aligned large font
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 30, "ROLL");

    snprintf(buf, sizeof(buf), "%+.1f", att->roll_deg);
    g_u8g2.setFont(u8g2_font_logisoso16_tf);
    uint8_t rw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - rw - 2, 38, buf);

    // PITCH — label at (2, 54) small font, value right-aligned large font
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 54, "PITCH");

    snprintf(buf, sizeof(buf), "%+.1f", att->pitch_deg);
    g_u8g2.setFont(u8g2_font_logisoso16_tf);
    uint8_t pw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - pw - 2, 62, buf);

    s_last_frame_us = 0;
    if (force_full) {
        s_screen = DISP_SCREEN_HOME_SIMPLE;
        s_last_status = status;
        s_last_top_s = secs;
        snprintf(s_last_header_right, sizeof(s_last_header_right),
                 "%s", right ? right : "");
        return finish_frame_full();
    }

    bool ok = true;
    if (top_changed) {
        ok &= finish_frame_area(0, 0, 16, 2);   // status + clock strip
        s_last_status = status;
        s_last_top_s = secs;
        snprintf(s_last_header_right, sizeof(s_last_header_right),
                 "%s", right ? right : "");
    }

    // Update only the changing numeric fields. The labels remain on-screen
    // from the first full home frame, cutting normal I2C traffic sharply.
    ok &= finish_frame_area(6, 2, 10, 3);       // roll value area
    ok &= finish_frame_area(6, 5, 10, 3);       // pitch value area
    return ok;
}

bool display_full_home(const attitude_t* att, const period_t* per,
                       status_t status, bool sd_ok, bool logging_on,
                       const char* header_right) {
    char buf[32];
    uint32_t secs = millis() / 1000;
    const char* right = (header_right && header_right[0]) ? header_right : nullptr;
    bool first_home = (s_screen != DISP_SCREEN_HOME_FULL);
    bool force_full = first_home || (millis() - s_last_full_ms > kHomeFullRefreshMs);
    bool top_changed = first_home || status != s_last_status ||
                       (!right && secs != s_last_top_s) ||
                       (right && strncmp(right, s_last_header_right,
                                         sizeof(s_last_header_right)) != 0);

    g_u8g2.clearBuffer();

    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 10, status_str(status));
    if (right) {
        snprintf(buf, sizeof(buf), "%s", right);
    } else {
        snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
                 (unsigned)(secs / 3600) % 24,
                 (unsigned)(secs % 3600) / 60,
                 (unsigned)(secs % 60));
    }
    uint8_t tw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - tw - 2, 10, buf);

    g_u8g2.drawStr(2, 25, "ROLL");
    snprintf(buf, sizeof(buf), "%+.1f", att->roll_deg);
    g_u8g2.setFont(u8g2_font_logisoso16_tf);
    uint8_t rw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - rw - 2, 34, buf);

    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 47, "PITCH");
    snprintf(buf, sizeof(buf), "%+.1f", att->pitch_deg);
    g_u8g2.setFont(u8g2_font_logisoso16_tf);
    uint8_t pw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(128 - pw - 2, 56, buf);

    g_u8g2.setFont(u8g2_font_5x8_tf);
    snprintf(buf, sizeof(buf), "T %.1f/%.1fs %s %s",
             per->roll_period_s, per->pitch_period_s,
             sd_ok ? "SDok" : "SD--",
             logging_on ? "LOG" : "OFF");
    g_u8g2.drawStr(2, 64, buf);

    s_last_frame_us = 0;
    if (force_full) {
        s_screen = DISP_SCREEN_HOME_FULL;
        s_last_status = status;
        s_last_top_s = secs;
        snprintf(s_last_header_right, sizeof(s_last_header_right),
                 "%s", right ? right : "");
        return finish_frame_full();
    }

    bool ok = true;
    if (top_changed) {
        ok &= finish_frame_area(0, 0, 16, 2);
        s_last_status = status;
        s_last_top_s = secs;
        snprintf(s_last_header_right, sizeof(s_last_header_right),
                 "%s", right ? right : "");
    }
    ok &= finish_frame_area(6, 2, 10, 3);
    ok &= finish_frame_area(6, 5, 10, 3);
    ok &= finish_frame_area(0, 7, 16, 1);
    return ok;
}

// Self-test page — 8 lines of 5x8 font on 128×64
// Shows live status for every subsystem; enter via encoder turn, exit same way.
bool display_self_test(const selftest_t* st) {
    uint32_t now = millis();
    if (s_screen == DISP_SCREEN_SELF_TEST && now - s_last_self_ms < 250) {
        return s_ok;
    }
    s_last_self_ms = now;

    char buf[28];
    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);

    // Row 1: centred title
    const char* title = "-- SELF TEST --";
    uint8_t tw = g_u8g2.getStrWidth(title);
    g_u8g2.drawStr((128 - tw) / 2, 8, title);

    // Row 2: OLED + IMU
    snprintf(buf, sizeof(buf), "OLED:%s  IMU:%s",
             st->oled_ok ? "OK" : "FAIL",
             st->imu_ok ? "OK" : "FAIL");
    g_u8g2.drawStr(0, 16, buf);

    // Row 3: live roll/pitch
    snprintf(buf, sizeof(buf), "R:%+.1f  P:%+.1f",
             st->roll_deg, st->pitch_deg);
    g_u8g2.drawStr(0, 24, buf);

    // Row 4: SD
    if (st->sd_ok && st->sd_size_mb > 0)
        snprintf(buf, sizeof(buf), "SD:OK  %4luMB", (unsigned long)st->sd_size_mb);
    else
        snprintf(buf, sizeof(buf), "SD:%s", st->sd_ok ? "OK" : "FAIL");
    g_u8g2.drawStr(0, 32, buf);

    // Row 5: I2C devices
    snprintf(buf, sizeof(buf), "I2C: %s", st->i2c_str);
    g_u8g2.drawStr(0, 40, buf);

    // Row 6: encoder count + knob
    snprintf(buf, sizeof(buf), "ENC:%+ld SW:%s",
             (long)st->enc_count,
             st->enc_sw ? "ON" : "off");
    g_u8g2.drawStr(0, 48, buf);

    // Row 7: KEY0 + select hint
    snprintf(buf, sizeof(buf), "KEY0:%s  OK=retest",
             st->key0 ? "ON" : "off");
    g_u8g2.drawStr(0, 56, buf);

    // Row 8: navigation hint right-aligned
    const char* hint = "TURN=back";
    uint8_t hw = g_u8g2.getStrWidth(hint);
    g_u8g2.drawStr(128 - hw, 64, hint);

    s_screen = DISP_SCREEN_SELF_TEST;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    return finish_frame_full();
}

bool display_menu(const char* title, const char* const* labels,
                  const char* const* values, uint8_t count, uint8_t selected) {
    uint32_t now = millis();
    if (s_screen == DISP_SCREEN_MENU &&
        selected == s_last_menu_sel &&
        now - s_last_menu_ms < kMenuRefreshMs) {
        return s_ok;
    }
    s_last_menu_ms = now;
    s_last_menu_sel = selected;

    char buf[32];
    uint8_t first = 0;
    if (selected >= 3) first = selected - 3;
    if (first + 4 > count && count > 4) first = count - 4;

    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);
    snprintf(buf, sizeof(buf), "%s %u/%u", title, (unsigned)(selected + 1), (unsigned)count);
    g_u8g2.drawStr(2, 10, buf);
    g_u8g2.drawHLine(0, 15, 128);

    for (uint8_t row = 0; row < 4 && first + row < count; row++) {
        uint8_t idx = first + row;
        uint8_t y = 26 + row * 10;
        g_u8g2.drawStr(0, y, idx == selected ? ">" : " ");
        g_u8g2.drawStr(8, y, labels[idx]);
        if (values && values[idx]) {
            uint8_t vw = g_u8g2.getStrWidth(values[idx]);
            g_u8g2.drawStr(126 - vw, y, values[idx]);
        }
    }

    s_screen = DISP_SCREEN_MENU;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    return finish_frame_full();
}

bool display_edit_value(const char* label, const char* value, const char* hint) {
    uint8_t vw;

    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 10, "EDIT");
    g_u8g2.drawHLine(0, 15, 128);

    g_u8g2.drawStr(2, 30, label);
    g_u8g2.setFont(u8g2_font_logisoso16_tf);
    vw = g_u8g2.getStrWidth(value);
    g_u8g2.drawStr(126 - vw, 52, value);

    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 64, hint);

    s_screen = DISP_SCREEN_EDIT;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    return finish_frame_full();
}

bool display_calibrate(const attitude_t* att) {
    char buf[32];

    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 10, "ZERO CALIBRATION");
    g_u8g2.drawHLine(0, 15, 128);
    g_u8g2.drawStr(2, 27, "Place level & still");
    snprintf(buf, sizeof(buf), "R:%+.1f  P:%+.1f", att->roll_deg, att->pitch_deg);
    g_u8g2.drawStr(2, 41, buf);
    g_u8g2.drawStr(2, 56, "KEY0=capture");
    g_u8g2.drawStr(2, 64, "TURN=cancel");

    s_screen = DISP_SCREEN_CALIBRATE;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    return finish_frame_full();
}

bool display_alarm_overlay(const attitude_t* att, status_t status, uint32_t now_ms) {
    char buf[32];
    const bool danger = status == ST_DANGER;
    const bool blink_on = danger ? ((now_ms / 250) % 2 == 0) : ((now_ms / 500) % 2 == 0);

    g_u8g2.clearBuffer();
    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 10, status_str(status));
    snprintf(buf, sizeof(buf), "R:%+.1f P:%+.1f", att->roll_deg, att->pitch_deg);
    uint8_t tw = g_u8g2.getStrWidth(buf);
    g_u8g2.drawStr(126 - tw, 10, buf);

    if (blink_on || status == ST_SENSOR_ERR) {
        g_u8g2.drawBox(0, 18, 128, 28);
        g_u8g2.setDrawColor(0);
        g_u8g2.setFont(u8g2_font_6x12_tf);
        const char* label =
            status == ST_DANGER ? "DANGER" :
            status == ST_WARNING ? "WARNING" : "SENSOR ERR";
        tw = g_u8g2.getStrWidth(label);
        g_u8g2.drawStr((128 - tw) / 2, 34, label);
        g_u8g2.setDrawColor(1);
    }

    g_u8g2.setFont(u8g2_font_5x8_tf);
    g_u8g2.drawStr(2, 56, "KEY0=ack/back");
    g_u8g2.drawStr(2, 64, "Clears below threshold");

    s_screen = DISP_SCREEN_ALARM;
    s_last_status = ST_SENSOR_ERR;
    s_last_top_s = UINT32_MAX;
    s_last_header_right[0] = '\0';
    return finish_frame_full();
}
