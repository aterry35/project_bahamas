#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "display_ui.h"
#include "display_driver.h"
#include "imu_calibration.h"
#include "configuration_manager.h"
#include "config.h"
#include "self_test.h"

enum UiScreen : uint8_t {
    UI_HOME_SIMPLE = 0,
    UI_HOME_FULL,
    UI_SETTINGS,
    UI_EDIT,
    UI_CALIBRATE,
    UI_SELF_TEST
};

enum MenuItem : uint8_t {
    MENU_ROLL_WARN = 0,
    MENU_ROLL_DANGER,
    MENU_PITCH_WARN,
    MENU_PITCH_DANGER,
    MENU_CONTRAST,
    MENU_BUZZER,
    MENU_LOGGING,
    MENU_LOG_RATE,
    MENU_ZERO_CAL,
    MENU_SELF_TEST,
    MENU_BACK,
    MENU_COUNT
};

static UiScreen s_screen = UI_HOME_SIMPLE;
static uint8_t s_menu = 0;
static uint8_t s_edit_item = 0;

static ui_action_t no_action(void) {
    ui_action_t a = {};
    return a;
}

static void menu_move(int8_t delta) {
    int next = (int)s_menu + delta;
    if (next < 0) next = MENU_COUNT - 1;
    if (next >= MENU_COUNT) next = 0;
    s_menu = (uint8_t)next;
}

static void cycle_contrast(config_t* cfg) {
    if (cfg->contrast == CFG_CONTRAST_LOW)      cfg->contrast = CFG_CONTRAST_MED;
    else if (cfg->contrast == CFG_CONTRAST_MED) cfg->contrast = CFG_CONTRAST_HIGH;
    else                                        cfg->contrast = CFG_CONTRAST_LOW;
}

static void cycle_log_rate(config_t* cfg) {
    if (cfg->log_rate_hz == 1)      cfg->log_rate_hz = 5;
    else if (cfg->log_rate_hz == 5) cfg->log_rate_hz = 10;
    else                            cfg->log_rate_hz = 1;
}

static void edit_adjust(config_t* cfg, int8_t dir) {
    float step = 0.5f * dir;
    switch (s_edit_item) {
        case MENU_ROLL_WARN:    cfg->roll_warn += step; break;
        case MENU_ROLL_DANGER:  cfg->roll_danger += step; break;
        case MENU_PITCH_WARN:   cfg->pitch_warn += step; break;
        case MENU_PITCH_DANGER: cfg->pitch_danger += step; break;
        default: break;
    }
    cfg_validate(cfg);
}

static bool item_is_editable(uint8_t item) {
    return item == MENU_ROLL_WARN || item == MENU_ROLL_DANGER ||
           item == MENU_PITCH_WARN || item == MENU_PITCH_DANGER;
}

static bool is_select(input_event_t ev) {
    return ev == INPUT_KEY_SHORT;
}

void ui_init(void) {
    s_screen = UI_HOME_SIMPLE;
    s_menu = 0;
    s_edit_item = 0;
}

ui_action_t ui_handle_input(input_event_t ev, const attitude_t* att,
                            config_t* cfg, cal_t* cal) {
    ui_action_t a = no_action();
    if (ev == INPUT_NONE) return a;

    switch (s_screen) {
        case UI_HOME_SIMPLE:
        case UI_HOME_FULL:
            if (ev == INPUT_TURN_CW || ev == INPUT_TURN_CCW) {
                s_screen = (s_screen == UI_HOME_SIMPLE) ? UI_HOME_FULL : UI_HOME_SIMPLE;
            } else if (is_select(ev)) {
                s_screen = UI_SETTINGS;
            }
            break;

        case UI_SETTINGS:
            if (ev == INPUT_TURN_CW) {
                menu_move(1);
            } else if (ev == INPUT_TURN_CCW) {
                menu_move(-1);
            } else if (is_select(ev)) {
                if (item_is_editable(s_menu)) {
                    s_edit_item = s_menu;
                    s_screen = UI_EDIT;
                } else if (s_menu == MENU_CONTRAST) {
                    cycle_contrast(cfg);
                    a.contrast_changed = true;
                    a.save_config = true;
                } else if (s_menu == MENU_BUZZER) {
                    cfg->buzzer_on = !cfg->buzzer_on;
                    a.save_config = true;
                } else if (s_menu == MENU_LOGGING) {
                    cfg->logging_on = !cfg->logging_on;
                    a.save_config = true;
                } else if (s_menu == MENU_LOG_RATE) {
                    cycle_log_rate(cfg);
                    a.save_config = true;
                } else if (s_menu == MENU_ZERO_CAL) {
                    s_screen = UI_CALIBRATE;
                } else if (s_menu == MENU_SELF_TEST) {
                    s_screen = UI_SELF_TEST;
                    a.run_selftest = true;
                } else if (s_menu == MENU_BACK) {
                    a.save_config = true;
                    s_screen = UI_HOME_SIMPLE;
                }
            }
            break;

        case UI_EDIT:
            if (ev == INPUT_TURN_CW) {
                edit_adjust(cfg, 1);
            } else if (ev == INPUT_TURN_CCW) {
                edit_adjust(cfg, -1);
            } else if (is_select(ev)) {
                cfg_validate(cfg);
                a.save_config = true;
                s_screen = UI_SETTINGS;
            }
            break;

        case UI_CALIBRATE:
            if (is_select(ev)) {
                cal_zero_now(att, cal);
                a.save_calibration = true;
                s_screen = UI_HOME_SIMPLE;
            } else if (ev == INPUT_TURN_CW || ev == INPUT_TURN_CCW) {
                s_screen = UI_HOME_SIMPLE;
            }
            break;

        case UI_SELF_TEST:
            if (is_select(ev)) {
                a.run_selftest = true;
            } else if (ev == INPUT_TURN_CCW || ev == INPUT_TURN_CW) {
                s_screen = UI_SETTINGS;
            }
            break;
    }

    return a;
}

static const char* contrast_label(uint8_t contrast) {
    if (contrast == CFG_CONTRAST_LOW) return "Low";
    if (contrast == CFG_CONTRAST_MED) return "Med";
    return "High";
}

static void make_settings_values(const config_t* cfg, char values[MENU_COUNT][10],
                                 const char* value_ptrs[MENU_COUNT]) {
    for (uint8_t i = 0; i < MENU_COUNT; i++) {
        values[i][0] = '\0';
        value_ptrs[i] = values[i];
    }
    snprintf(values[MENU_ROLL_WARN], sizeof(values[0]), "%.1f", cfg->roll_warn);
    snprintf(values[MENU_ROLL_DANGER], sizeof(values[0]), "%.1f", cfg->roll_danger);
    snprintf(values[MENU_PITCH_WARN], sizeof(values[0]), "%.1f", cfg->pitch_warn);
    snprintf(values[MENU_PITCH_DANGER], sizeof(values[0]), "%.1f", cfg->pitch_danger);
    snprintf(values[MENU_CONTRAST], sizeof(values[0]), "%s", contrast_label(cfg->contrast));
    snprintf(values[MENU_BUZZER], sizeof(values[0]), "%s", cfg->buzzer_on ? "On" : "Off");
    snprintf(values[MENU_LOGGING], sizeof(values[0]), "%s", cfg->logging_on ? "On" : "Off");
    snprintf(values[MENU_LOG_RATE], sizeof(values[0]), "%uHz", cfg->log_rate_hz);
}

static bool render_settings(const config_t* cfg) {
    static const char* labels[MENU_COUNT] = {
        "Roll warn",
        "Roll danger",
        "Pitch warn",
        "Pitch danger",
        "Contrast",
        "Buzzer",
        "Logging",
        "Log rate",
        "Zero-cal",
        "Self-test",
        "Back"
    };
    char values[MENU_COUNT][10];
    const char* value_ptrs[MENU_COUNT];
    make_settings_values(cfg, values, value_ptrs);
    return display_menu("SETTINGS", labels, value_ptrs, MENU_COUNT, s_menu);
}

static bool render_edit(const config_t* cfg) {
    char value[16];
    const char* label = "";
    float v = 0.0f;

    switch (s_edit_item) {
        case MENU_ROLL_WARN:    label = "Roll warn"; v = cfg->roll_warn; break;
        case MENU_ROLL_DANGER:  label = "Roll danger"; v = cfg->roll_danger; break;
        case MENU_PITCH_WARN:   label = "Pitch warn"; v = cfg->pitch_warn; break;
        case MENU_PITCH_DANGER: label = "Pitch danger"; v = cfg->pitch_danger; break;
        default:                label = "Value"; break;
    }
    snprintf(value, sizeof(value), "%.1f deg", v);
    return display_edit_value(label, value, "Turn adj  KEY=save");
}

bool ui_render(const ui_render_context_t* ctx) {
    if (ctx->status != ST_NORMAL) {
        return display_alarm_overlay(ctx->att, ctx->status, ctx->now_ms);
    }

    switch (s_screen) {
        case UI_HOME_SIMPLE:
            return display_simple_home(ctx->att, ctx->status, ctx->net_label);
        case UI_HOME_FULL:
            return display_full_home(ctx->att, ctx->per, ctx->status,
                                     ctx->sd_ok, ctx->cfg->logging_on,
                                     ctx->net_label);
        case UI_SETTINGS:
            return render_settings(ctx->cfg);
        case UI_EDIT:
            return render_edit(ctx->cfg);
        case UI_CALIBRATE:
            return display_calibrate(ctx->att);
        case UI_SELF_TEST: {
            selftest_t st = {};
            st.oled_ok = display_is_ok();
            st.imu_ok = ctx->imu_ok;
            st.roll_deg = ctx->att->roll_deg;
            st.pitch_deg = ctx->att->pitch_deg;
            st.sd_ok = ctx->sd_ok;
            st.sd_size_mb = ctx->sd_size_mb;
            st.enc_count = ctx->enc_count;
            st.enc_sw = ctx->enc_sw;
            st.key0 = ctx->key0;
            strncpy(st.i2c_str, ctx->i2c_str ? ctx->i2c_str : "n/a", sizeof(st.i2c_str));
            return display_self_test(&st);
        }
    }
    return display_simple_home(ctx->att, ctx->status, ctx->net_label);
}

bool ui_is_selftest(void) {
    return s_screen == UI_SELF_TEST;
}
