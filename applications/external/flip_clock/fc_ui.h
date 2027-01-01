#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    FcWidth = 128,
    FcHeight = 64,
    FcFrameBytes = FcWidth * FcHeight / 8,
    FcFlipSteps = 10,
    FcLastStep = FcFlipSteps + 3,
    FcStepMs = 44,
};

typedef enum {
    FcClock,
    FcMenu,
    FcSetAlarm
} FcPage;
typedef enum {
    FcDate,
    FcDay,
    FcLight,
    FcAlarmItem,
    FcLanguage,
    FcRows
} FcRow;
typedef enum {
    FcAuto,
    FcOn,
    FcOff,
    FcLightCount
} FcLightMode;
typedef enum {
    FcHour,
    FcMinute,
    FcEnabled,
    FcFields
} FcField;

typedef struct {
    uint8_t date;
    uint8_t day;
    uint8_t light;
    uint8_t ru;
} FcPrefs;

typedef struct {
    uint8_t hour, minute;
    bool enabled;
} FcAlarm;

typedef struct {
    uint16_t year;
    uint8_t month, day, weekday;
    uint16_t minutes;
} FcTime;

typedef struct {
    FcTime now;
    FcPrefs prefs;
    FcAlarm alarm;
    FcAlarm draft;
    FcPage page;
    uint8_t row, field;
    uint16_t from_minutes;
    uint8_t step;
    bool save_error;
} FcState;

typedef struct {
    uint8_t bits[FcFrameBytes];
} FcFrame;

void fc_draw(FcFrame* frame, const FcState* state);
