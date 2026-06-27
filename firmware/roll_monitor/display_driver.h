#pragma once
#include <stdint.h>
#include "types.h"
#include "self_test.h"

bool display_init(void);
bool display_recover(void);
bool display_is_ok(void);
uint32_t display_last_frame_us(void);
uint32_t display_fail_count(void);
void display_set_contrast(uint8_t contrast);
bool display_boot_progress(const char* msg, uint8_t pct);
bool display_simple_home(const attitude_t* att, status_t status,
                         const char* header_right);
bool display_full_home(const attitude_t* att, const period_t* per,
                       status_t status, bool sd_ok, bool logging_on,
                       const char* header_right);
bool display_self_test(const selftest_t* st);
bool display_menu(const char* title, const char* const* labels,
                  const char* const* values, uint8_t count, uint8_t selected);
bool display_edit_value(const char* label, const char* value, const char* hint);
bool display_calibrate(const attitude_t* att);
bool display_alarm_overlay(const attitude_t* att, status_t status, uint32_t now_ms);
