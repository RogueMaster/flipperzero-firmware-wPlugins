#pragma once

#include <input/input.h>
#include <stdbool.h>
#include <stdint.h>

void input_router_reset(void);
bool input_router_filter(const InputEvent* event, uint32_t now);
