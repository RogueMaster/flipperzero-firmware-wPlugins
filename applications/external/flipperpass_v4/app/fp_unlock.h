#pragma once
#include "fp_app.h"

void fp_unlock_start(FpApp* app, size_t length);
bool fp_unlock_poll(FpApp* app);
