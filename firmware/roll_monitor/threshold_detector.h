#pragma once
#include "types.h"

status_t threshold_eval(const attitude_t* a, const config_t* c);
bool     event_poll(event_t* out);    // true (once) when an event closes
uint32_t event_active_id(void);       // current active event ID, 0 if none
