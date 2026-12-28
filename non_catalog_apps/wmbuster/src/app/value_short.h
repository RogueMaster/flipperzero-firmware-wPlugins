#pragma once
/* The reading as the meter list shows it: at most about 8 characters, so
 * every column keeps its place ("4260000 Wh" -> "4260 kWh", "208.461 m^3"
 * -> "208.4 m3", "15310 kWh" -> "15.3 MWh"). Digits are cut, never rounded
 * up; the detail screen has the full value. A text that is not a number
 * with a unit is copied. No furi includes: host-tested. */

#include <stddef.h>

void wmbus_value_short(const char* in, char* out, size_t cap);
