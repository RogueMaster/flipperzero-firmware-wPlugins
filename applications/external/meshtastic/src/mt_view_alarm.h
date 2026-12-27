// Alarm: a Detection Sensor message (a tripwire node's "motion detected") or a message
// with the bell in it takes the screen, until it is acknowledged with OK or Back.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewAlarm MtViewAlarm;

// OK or Back. Called on the GUI thread.
typedef void (*MtViewAlarmAckCallback)(void* context);

MtViewAlarm* mt_view_alarm_alloc(MtModel* model);
void mt_view_alarm_free(MtViewAlarm* view);
View* mt_view_alarm_get_view(MtViewAlarm* view);
void mt_view_alarm_set_ack_callback(
    MtViewAlarm* view,
    MtViewAlarmAckCallback callback,
    void* context);

// The message to show (by its seq), and how many alarms have come since the last
// acknowledgement. Safe from any thread.
void mt_view_alarm_set(MtViewAlarm* view, uint32_t message_seq, uint16_t count);

// Redraw: the screen flashes with the clock. Safe to call from any thread.
void mt_view_alarm_update(MtViewAlarm* view);
