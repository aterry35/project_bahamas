#pragma once
#include "types.h"

void cal_default(cal_t* c);
bool cal_gyro_bias(cal_t* c);           // average CFG_GYRO_CAL_SAMPLES still samples
void cal_apply(imu_raw_t* io, const cal_t* c);
bool cal_zero_now(const attitude_t* now, cal_t* c);
bool cal_load(cal_t* c);               // V1 stub: loads defaults
bool cal_save(const cal_t* c);         // V1 stub: no-op (NVS in Phase 5)
