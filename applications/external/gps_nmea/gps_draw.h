#pragma once

#include "gps_uart.h"

#include <gui/canvas.h>

typedef enum {
    GpsSpeedUnitKnots,
    GpsSpeedUnitKph,
    GpsSpeedUnitMph,
    GpsSpeedUnitCount,
} GpsSpeedUnit;

extern const char* const gps_speed_unit_names[GpsSpeedUnitCount];

typedef struct {
    GpsStatus status;
    GpsLink link;
    GpsSpeedUnit speed_unit;
    uint32_t baudrate;
    uint32_t phase; // moves the waiting bar, add 1 about 10 times a second
    char notice[20]; // what a held key just changed, in place of the header's facts
} GpsScreen;

/** Whether the screen offers Right for the next baud rate. */
bool gps_screen_offers_baudrate(const GpsScreen* screen);

void gps_draw(Canvas* canvas, const GpsScreen* screen);
