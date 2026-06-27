#pragma once
#include "types.h"

void cfg_defaults(config_t* c);
void cfg_validate(config_t* c);
bool cfg_load(config_t* c);
bool cfg_save(const config_t* c);
