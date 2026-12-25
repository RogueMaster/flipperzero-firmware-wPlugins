#include "gps_draw.h"
#include "constants.h"
#include "ink/ink.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>

const char* const gps_speed_unit_names[GpsSpeedUnitCount] = {
    [GpsSpeedUnitKnots] = "kn",
    [GpsSpeedUnitKph] = "km/h",
    [GpsSpeedUnitMph] = "mi/h",
};

bool gps_screen_offers_baudrate(const GpsScreen* screen) {
    return screen->link == GpsLinkGarbled;
}

static bool gps_status_has_fix(const GpsStatus* status) {
    return (status->valid || status->fix_quality > 0) && !isnan(status->latitude) &&
           !isnan(status->longitude);
}

static void gps_draw_header(Canvas* canvas, const GpsScreen* screen) {
    const GpsStatus* status = &screen->status;
    char info[40] = "";
    if(screen->notice[0]) {
        snprintf(info, sizeof(info), "%s", screen->notice);
    } else if(screen->link != GpsLinkOk) {
        snprintf(info, sizeof(info), "%lu baud", screen->baudrate);
    } else {
        // Either may be missing: not every module sends the satellites, and time comes later
        char sats[16] = "";
        char time[20] = "";
        const bool both = status->satellites_tracked >= 0 && status->time_hours >= 0;
        if(status->satellites_tracked >= 0) {
            snprintf(sats, sizeof(sats), "%d sats", status->satellites_tracked);
        }
        if(status->time_hours >= 0) {
            snprintf(
                time,
                sizeof(time),
                "%02u:%02u:%02u UTC",
                (uint8_t)status->time_hours,
                (uint8_t)status->time_minutes,
                (uint8_t)status->time_seconds);
        }
        snprintf(info, sizeof(info), "%s%s%s", sats, both ? ", " : "", time);
    }
    ink_header(canvas, "GPS", info);
}

static void gps_draw_fix(Canvas* canvas, const GpsScreen* screen) {
    const GpsStatus* status = &screen->status;
    char text[40];

    float speed = status->speed;
    if(screen->speed_unit == GpsSpeedUnitKph) speed *= (float)KNOTS_TO_KPH;
    if(screen->speed_unit == GpsSpeedUnitMph) speed *= (float)KNOTS_TO_MPH;
    if(isnan(speed)) {
        snprintf(text, sizeof(text), "-");
    } else {
        snprintf(text, sizeof(text), "%.1f", (double)speed);
    }
    ink_reading(canvas, 30, text, gps_speed_unit_names[screen->speed_unit]);

    snprintf(
        text, sizeof(text), "%.6f, %.6f", (double)status->latitude, (double)status->longitude);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignBottom, text);

    if(isnan(status->altitude)) {
        snprintf(text, sizeof(text), "-");
    } else {
        snprintf(
            text,
            sizeof(text),
            "%ld %c",
            (int32_t)roundf(status->altitude),
            tolower((int)status->altitude_units));
    }
    ink_fact(canvas, 2, 50, 54, "Alt", text);

    // Modules leave the course out while standing still
    if(isnan(status->course)) {
        snprintf(text, sizeof(text), "-");
    } else {
        snprintf(text, sizeof(text), "%ld deg", (int32_t)roundf(status->course) % 360);
    }
    ink_fact(canvas, 60, 50, 66, "Course", text);
}

static void gps_draw_waiting(Canvas* canvas, const char* title, const char* hint, uint32_t phase) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 26, title);
    ink_busy(canvas, 2, 30, 124, phase);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 47, hint);
}

void gps_draw(Canvas* canvas, const GpsScreen* screen) {
    gps_draw_header(canvas, screen);

    switch(screen->link) {
    case GpsLinkWaiting:
        gps_draw_waiting(canvas, "Waiting for data", "Module TX goes to pin 14", screen->phase);
        break;
    case GpsLinkSilent:
        ink_verdict(
            canvas, InkGlyphCross, "No data", "Check power and wires:", "module TX to pin 14");
        break;
    case GpsLinkGarbled:
        ink_verdict(
            canvas,
            InkGlyphUnknown,
            "Can't read the data",
            "The module may use",
            "another baud rate");
        break;
    case GpsLinkAsleep:
        ink_verdict(
            canvas, InkGlyphNone, "Module is asleep", "Turn Deep sleep off", "in Settings");
        break;
    case GpsLinkOk:
        if(gps_status_has_fix(&screen->status)) {
            gps_draw_fix(canvas, screen);
        } else {
            gps_draw_waiting(
                canvas, "Looking for satellites", "Best outside, open sky", screen->phase);
        }
        break;
    }

    ink_keys(canvas, NULL, "Settings", gps_screen_offers_baudrate(screen) ? "Next baud" : NULL);
}
