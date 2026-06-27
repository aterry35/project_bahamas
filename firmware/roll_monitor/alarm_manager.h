#pragma once
#include "types.h"

void     alarm_init(void);
void     alarm_set(status_t s);
void     alarm_set_buzzer_enabled(bool enabled);
void     alarm_ack(void);
void     alarm_tick(uint32_t now_ms);
bool     alarm_active(void);
status_t alarm_status(void);
void     alarm_selftest_start(void);  // triggers G→Y→R→buzz sweep (~900 ms)
