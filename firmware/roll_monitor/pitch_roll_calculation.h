#pragma once
#include "types.h"

void angles_finalize(attitude_t* a, const cal_t* c);
bool angles_sane(const attitude_t* a);
