#pragma once

#include <furi.h>
#include <stdbool.h>

#define TELEMETRY_LINE_MAX 128

typedef struct {
    char text[TELEMETRY_LINE_MAX];
} TelemetryLine;

typedef struct TelemetryUsb TelemetryUsb;

TelemetryUsb* telemetry_usb_alloc(FuriMessageQueue* line_queue);

void telemetry_usb_free(TelemetryUsb* telemetry_usb);

/* Enable or disable USB CDC dual-port telemetry (enabled in Bluetooth mode, disabled in USB HID mode). */
void telemetry_usb_set_enabled(TelemetryUsb* telemetry_usb, bool enabled);

/* Request an immediate status refresh from the host companion bridge. */
void telemetry_usb_ping(TelemetryUsb* telemetry_usb);

bool telemetry_usb_is_connected(const TelemetryUsb* telemetry_usb);
