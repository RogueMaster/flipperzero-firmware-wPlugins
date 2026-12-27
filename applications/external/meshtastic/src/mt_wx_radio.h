// The Flipper's own Sub-GHz radio listening on 433.92 MHz for weather sensors.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_wx.h"

#include <furi.h>

typedef struct MtWxRadio MtWxRadio;

// A sensor was heard (once for a transmission, however often it repeated itself).
// Called on the listener's thread.
typedef void (*MtWxRadioCallback)(void* context, const MtWxReading* reading);

MtWxRadio* mt_wx_radio_alloc(MtWxRadioCallback callback, void* context);
void mt_wx_radio_free(MtWxRadio* radio);

// Listening has the Sub-GHz radio to itself from start to stop.
void mt_wx_radio_start(MtWxRadio* radio);
void mt_wx_radio_stop(MtWxRadio* radio);
bool mt_wx_radio_running(MtWxRadio* radio);
