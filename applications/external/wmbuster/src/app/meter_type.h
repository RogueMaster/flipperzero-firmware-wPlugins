#pragma once
/* The type filter of the meter list: which group of types a meter is in. No
 * furi includes, so it builds in the host tests. */

#include <stdbool.h>
#include <stdint.h>

#include "meter.h"
#include "settings.h"

/* The group of a meter by the type it is shown with (`medium`,
 * meter_shown_medium) and, for the few that send another type than theirs, by
 * their make. Never WmbusTypeAll; WmbusTypeOther when nothing fits, such as an
 * unknown radio converter that does not name its meter. */
WmbusTypeFilter meter_type_of(uint16_t manuf, uint8_t version, uint8_t medium);

/* `filter` shows this meter. */
bool meter_type_shows(WmbusTypeFilter filter, const WmbusMeter* m);
