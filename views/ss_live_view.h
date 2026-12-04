#pragma once

#include <gui/view.h>

#include "../ss_events.h"

/* Home screen: frequency, measured signal strength and a message. */
typedef struct SsLiveView SsLiveView;
typedef void (*SsLiveViewCallback)(SsEvent event, void* context);

SsLiveView* ss_live_view_alloc(SsLiveViewCallback callback, void* context);
void ss_live_view_free(SsLiveView* live_view);
View* ss_live_view_get_view(SsLiveView* live_view);

void ss_live_view_set_frequency(SsLiveView* live_view, uint32_t frequency_hz);
void ss_live_view_set_rssi(SsLiveView* live_view, float rssi_dbm);

/* Up to two lines. The text must outlive the view. */
void ss_live_view_set_message(SsLiveView* live_view, const char* message);
