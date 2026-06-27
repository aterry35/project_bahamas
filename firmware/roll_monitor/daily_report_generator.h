#pragma once
#include "types.h"

void daily_init(const char* date);
void daily_update(const attitude_t* att, const period_t* per,
                  bool is_warn_event, bool is_danger_event);
void daily_get_summary(daily_summary_t* out);
