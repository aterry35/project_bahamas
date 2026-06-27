#pragma once
#include <stdint.h>

typedef enum {
    INPUT_NONE = 0,
    INPUT_TURN_CW,
    INPUT_TURN_CCW,
    INPUT_PRESS,
    INPUT_HOLD,
    INPUT_KEY_SHORT,
    INPUT_KEY_HOLD
} input_event_t;

void input_init(void);
input_event_t input_poll(uint32_t now_ms);
int32_t input_encoder_count(void);
bool input_encoder_pressed(void);
bool input_key_pressed(void);
