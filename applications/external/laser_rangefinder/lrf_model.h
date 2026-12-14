#pragma once

#include "drivers/accel_i2c.h"
#include "measurement/height_flow.h"
#include "measurement/ab_flow.h"
#include "services/lrf_settings.h"

/* Shared application data. Rendering consumes snapshots and never changes
 * hardware state; input callbacks send actions to the application thread. */
typedef enum {
    LrfPageSingle,
    LrfPageScan,
    LrfPageHeight,
    LrfPageAB,
    LrfPageLevel,
    LrfPageAbout,
    LrfPageSetup,
    LrfPageCount,
} LrfPage;

typedef enum {
    LrfOrientHoriz,
    LrfOrientVert,
    LrfOrientVertFlip,
    LrfOrientCount,
} LrfOrient;

/* Application-thread snapshot, synchronized by ViewModelTypeLocking. */
typedef struct {
    LrfPage page;
    LrfUnit unit;
    LrfSpeed speed;
    LrfOrient orient;
    bool busy, aim, rear, have_distance, have_voltage, accel_valid, ready, serial_ok;
    bool result_stale, scan_enabled, accel_initialized;
    uint32_t distance, samples, tx, rx, frames, bad, dropped, errors;
    uint16_t quality, hardware, software, voltage_mv, last_reg;
    uint8_t who_am_i;
    bool level_flat, level_along_x, level_centered, calibrating;
    float level_angle, height_angle;
    uint8_t about_page; /* About page 0 = spec, 1 = NFC shop URL */
    bool nfc_active;
    HeightReading height;
    AbReading ab;
    AccelI2cSample accel;
    const char* status;
} LrfUiModel;

/* Menu order and target pages are defined once by lrf_menu. */
typedef struct {
    uint8_t slot, count;
} LrfMenuModel;

typedef struct {
    uint8_t selected;
    LrfSettings values;
    bool save_failed;
} LrfSettingsModel;
