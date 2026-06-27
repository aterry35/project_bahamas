#pragma once
#include "types.h"

void fusion_init(float alpha);
void fusion_update(const imu_raw_t* s, float dt_s, attitude_t* out);
void fusion_reset(const imu_raw_t* seed);
