#pragma once
#include "types.h"

typedef enum { SD_LOG_OK = 0, SD_LOG_ERR = 1, SD_LOG_NO_CARD = 2 } sd_log_status_t;

bool            sd_init(void);
sd_log_status_t sd_get_status(void);
uint32_t        sd_card_size_mb(void);
void            sd_log_continuous(const attitude_t* att, const imu_raw_t* raw,
                                   const period_t* per, status_t st,
                                   uint32_t active_event_id);
void            sd_log_event(const event_t* ev);
void            sd_log_summary(const daily_summary_t* sum);
void            sd_flush_close(void);
