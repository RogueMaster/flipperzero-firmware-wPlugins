// Sensors: the 433 MHz weather sensors heard, and which one of them this radio speaks
// for on the mesh (its readings go out as the radio's environment telemetry).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_view_header.h"
#include "mt_wx.h"
#include <gui/view.h>

#define MT_SENSORS_MAX 8
// No sensor is bridged.
#define MT_SENSOR_NONE 0xFFFFFFFFu

typedef struct MtViewSensors MtViewSensors;

// OK on a sensor: bridge it, or stop bridging it. `key` is mt_view_sensors_key of the
// one now bridged, or MT_SENSOR_NONE. Called on the GUI thread.
typedef void (*MtViewSensorsBridgeCallback)(void* context, uint32_t key);

// What names a sensor: its kind, id and channel.
uint32_t mt_view_sensors_key(const MtWxReading* reading);

MtViewSensors* mt_view_sensors_alloc(void);
void mt_view_sensors_free(MtViewSensors* view);
View* mt_view_sensors_get_view(MtViewSensors* view);
void mt_view_sensors_set_bridge_callback(
    MtViewSensors* view,
    MtViewSensorsBridgeCallback callback,
    void* context);
void mt_view_sensors_set_page_callback(
    MtViewSensors* view,
    MtViewPageCallback callback,
    void* context);

// Whether the radio is listening (the setting), and which sensor is bridged.
void mt_view_sensors_set_state(MtViewSensors* view, bool listening, uint32_t bridged_key);
// A sensor was heard. Safe from any thread.
void mt_view_sensors_heard(MtViewSensors* view, const MtWxReading* reading);
// Redraw (the ages). Safe to call from any thread.
void mt_view_sensors_update(MtViewSensors* view);
