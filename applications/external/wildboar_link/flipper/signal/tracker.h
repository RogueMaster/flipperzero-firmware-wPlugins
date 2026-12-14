#pragma once
#include "history.h"
#include <gui/canvas.h>
#include <notification/notification.h>

typedef enum {
    SignalWaiting,
    SignalScanning,
    SignalReading
} SignalPhase;
typedef enum {
    SignalUnexported,
    SignalSaved,
    SignalSaveFailed
} SignalExport;
typedef struct {
    SignalHistory history;
    uint8_t address[6], address_type;
    uint8_t interval, feedback;
    uint16_t lookup_index, lookup_count;
    uint32_t started, completed;
    SignalPhase phase;
    SignalExport exported;
    bool selected, running, immediate, ble, feedback_pending, save_pending;
} SignalTracker;

void signal_tracker_complete(SignalTracker* tracker, int16_t rssi);
bool signal_tracker_due(const SignalTracker* tracker);
void signal_tracker_draw(Canvas* canvas, const SignalTracker* tracker, bool connected);
void signal_tracker_feedback(NotificationApp* notification, unsigned mode);
bool signal_tracker_export(const SignalTracker* tracker);
