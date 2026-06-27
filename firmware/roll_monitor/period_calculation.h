#pragma once
#include "types.h"

void     period_update(float roll_deg, float pitch_deg, uint32_t t_ms);
period_t period_get(void);
void     period_reset(void);
