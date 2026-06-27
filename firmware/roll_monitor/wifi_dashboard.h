#pragma once

#include <stddef.h>
#include "types.h"

typedef bool (*dashboard_config_reader_t)(config_t* out);
typedef bool (*dashboard_config_writer_t)(const config_t* in);

void wifi_dashboard_begin(dashboard_config_reader_t reader,
                          dashboard_config_writer_t writer);
void wifi_dashboard_loop(void);
void wifi_dashboard_update(const attitude_t* att, const period_t* per,
                           status_t status, bool sd_ok,
                           uint32_t active_event_id,
                           const daily_summary_t* daily);
void wifi_dashboard_oled_label(char* out, size_t out_len);

