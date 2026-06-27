#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "rtc_time_manager.h"

void rtc_init(void) {
    // Wire1.begin(PIN_RTC_SDA, PIN_RTC_SCL) + DS3231 setup goes here
}

void rtc_now(timestamp_t* ts) {
    uint32_t total_s = millis() / 1000;
    uint32_t h       = total_s / 3600;
    uint32_t m       = (total_s % 3600) / 60;
    uint32_t s       = total_s % 60;

    snprintf(ts->time_str, sizeof(ts->time_str), "%02lu:%02lu:%02lu",
             (unsigned long)h, (unsigned long)m, (unsigned long)s);
    strncpy(ts->date, "0000-00-00", sizeof(ts->date));
    snprintf(ts->iso, sizeof(ts->iso), "0000-00-00T%s", ts->time_str);
    ts->epoch      = total_s;
    ts->rtc_status = RTC_NO_RTC;
}

bool rtc_date_changed(const timestamp_t* prev, const timestamp_t* curr) {
    // No RTC — daily rotation activates once DS3231 is fitted
    (void)prev; (void)curr;
    return false;
}
