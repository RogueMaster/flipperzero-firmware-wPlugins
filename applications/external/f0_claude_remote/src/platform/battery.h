#pragma once

#include <furi.h>

typedef struct Battery Battery;

typedef void (*BatteryCallback)(uint8_t charge, bool charging, void* context);

/* Calls callback with the reading before it returns, then after each event, on the loop's thread. */
Battery* battery_alloc(FuriEventLoop* event_loop, BatteryCallback callback, void* context);

void battery_free(Battery* battery);
