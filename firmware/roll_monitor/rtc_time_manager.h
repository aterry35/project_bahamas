#pragma once
#include "types.h"

// Stub — DS3231 not yet installed (see CLAUDE.md: future Wire1 on GPIO 8/9).
// Returns RTC_NO_RTC and formats time as uptime from millis().
// Replace the .cpp body when DS3231 arrives; this header stays the same.

void rtc_init(void);
void rtc_now(timestamp_t* ts);
bool rtc_date_changed(const timestamp_t* prev, const timestamp_t* curr);
