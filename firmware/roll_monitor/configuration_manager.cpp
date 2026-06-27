#include <Arduino.h>
#include <Preferences.h>
#include "configuration_manager.h"
#include "config.h"

static const char* kNamespace = "rollmon_cfg";
static const uint32_t kMagic = 0x524D4346UL; // RMCF

void cfg_defaults(config_t* c) {
    c->roll_warn     = CFG_ROLL_WARN_DEG;
    c->roll_danger   = CFG_ROLL_DANGER_DEG;
    c->pitch_warn    = CFG_PITCH_WARN_DEG;
    c->pitch_danger  = CFG_PITCH_DANGER_DEG;
    c->contrast      = CFG_CONTRAST_DEFAULT;
    c->buzzer_on     = true;
    c->logging_on    = true;
    c->log_rate_hz   = CFG_LOG_RATE_HZ;
    c->comp_alpha    = CFG_COMP_ALPHA;
    c->crc           = kMagic;
}

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void cfg_validate(config_t* c) {
    c->roll_warn    = clampf(c->roll_warn, 1.0f, 89.0f);
    c->roll_danger  = clampf(c->roll_danger, c->roll_warn + CFG_THRESHOLD_HYST_DEG, 90.0f);
    c->pitch_warn   = clampf(c->pitch_warn, 1.0f, 89.0f);
    c->pitch_danger = clampf(c->pitch_danger, c->pitch_warn + CFG_THRESHOLD_HYST_DEG, 90.0f);

    if (c->log_rate_hz != 1 && c->log_rate_hz != 5 && c->log_rate_hz != 10) {
        c->log_rate_hz = CFG_LOG_RATE_HZ;
    }

    c->comp_alpha = clampf(c->comp_alpha, 0.80f, 0.995f);
    c->crc = kMagic;
}

bool cfg_load(config_t* c) {
    cfg_defaults(c);

    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        Serial.println("[cfg] NVS open failed, using defaults");
        return false;
    }

    if (prefs.getUInt("magic", 0) != kMagic) {
        prefs.end();
        Serial.println("[cfg] No saved config, using defaults");
        return false;
    }

    c->roll_warn    = prefs.getFloat("rollWarn", c->roll_warn);
    c->roll_danger  = prefs.getFloat("rollDanger", c->roll_danger);
    c->pitch_warn   = prefs.getFloat("pitchWarn", c->pitch_warn);
    c->pitch_danger = prefs.getFloat("pitchDanger", c->pitch_danger);
    c->contrast     = prefs.getUChar("contrast", c->contrast);
    c->buzzer_on    = prefs.getBool("buzzer", c->buzzer_on);
    c->logging_on   = prefs.getBool("logging", c->logging_on);
    c->log_rate_hz  = prefs.getUChar("logRate", c->log_rate_hz);
    c->comp_alpha   = prefs.getFloat("alpha", c->comp_alpha);
    prefs.end();

    cfg_validate(c);
    Serial.println("[cfg] Loaded config from NVS");
    return true;
}

bool cfg_save(const config_t* c) {
    config_t copy = *c;
    cfg_validate(&copy);

    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        Serial.println("[cfg] NVS open failed, config not saved");
        return false;
    }

    bool ok = true;
    ok &= prefs.putUInt("magic", kMagic) > 0;
    ok &= prefs.putFloat("rollWarn", copy.roll_warn) > 0;
    ok &= prefs.putFloat("rollDanger", copy.roll_danger) > 0;
    ok &= prefs.putFloat("pitchWarn", copy.pitch_warn) > 0;
    ok &= prefs.putFloat("pitchDanger", copy.pitch_danger) > 0;
    ok &= prefs.putUChar("contrast", copy.contrast) > 0;
    ok &= prefs.putBool("buzzer", copy.buzzer_on) > 0;
    ok &= prefs.putBool("logging", copy.logging_on) > 0;
    ok &= prefs.putUChar("logRate", copy.log_rate_hz) > 0;
    ok &= prefs.putFloat("alpha", copy.comp_alpha) > 0;
    prefs.end();

    Serial.printf("[cfg] Save %s\n", ok ? "OK" : "FAILED");
    return ok;
}
