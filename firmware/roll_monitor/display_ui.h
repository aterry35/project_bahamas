#pragma once
#include <stdint.h>
#include "types.h"
#include "input_driver.h"

typedef struct {
    bool ack_alarm;
    bool run_selftest;
    bool save_config;
    bool save_calibration;
    bool contrast_changed;
} ui_action_t;

typedef struct {
    const attitude_t* att;
    const period_t* per;
    status_t status;
    const config_t* cfg;
    bool imu_ok;
    bool sd_ok;
    uint32_t sd_size_mb;
    int32_t enc_count;
    bool enc_sw;
    bool key0;
    const char* i2c_str;
    const char* net_label;
    uint32_t now_ms;
} ui_render_context_t;

void ui_init(void);
ui_action_t ui_handle_input(input_event_t ev, const attitude_t* att,
                            config_t* cfg, cal_t* cal);
bool ui_render(const ui_render_context_t* ctx);
bool ui_is_selftest(void);
