#pragma once
#include "types.h"

bool imu_init(void);
bool imu_read(imu_raw_t* out);
bool imu_present(void);
bool imu_recover(void);
