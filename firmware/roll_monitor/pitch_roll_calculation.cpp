#include <Arduino.h>
#include <math.h>
#include "pitch_roll_calculation.h"

void angles_finalize(attitude_t* a, const cal_t* c) {
    a->roll_deg  -= c->zero_roll_deg;
    a->pitch_deg -= c->zero_pitch_deg;
}

bool angles_sane(const attitude_t* a) {
    if (isnan(a->roll_deg)  || isnan(a->pitch_deg))  return false;
    if (isinf(a->roll_deg)  || isinf(a->pitch_deg))  return false;
    if (fabsf(a->roll_deg)  > 90.0f)                 return false;
    if (fabsf(a->pitch_deg) > 90.0f)                 return false;
    return true;
}
