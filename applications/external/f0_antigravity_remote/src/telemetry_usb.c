#include "telemetry_usb.h"

#include <furi_hal_usb.h>
#include <furi_hal_usb_cdc.h>
#include <stdlib.h>
#include <string.h>

#define TELEMETRY_CDC_IF 1

struct TelemetryUsb {
    FuriMessageQueue* line_queue;
    FuriHalUsbInterface* previous;
    bool enabled;
    bool connected;

    char accum[TELEMETRY_LINE_MAX];
    size_t accum_len;
};

static void telemetry_usb_state_cb(void* context, CdcState state) {
    TelemetryUsb* usb = context;
    usb->connected = (state == CdcStateConnected);
}

static void telemetry_usb_rx_cb(void* context) {
    TelemetryUsb* usb = context;
    uint8_t buf[CDC_DATA_SZ];
    int32_t len = furi_hal_cdc_receive(TELEMETRY_CDC_IF, buf, sizeof(buf));

    if(len <= 0) {
        return;
    }

    for(int32_t i = 0; i < len; i++) {
        char c = (char)buf[i];
        if(c == '\r') {
            continue;
        }
        if(c == '\n') {
            if(usb->accum_len > 0) {
                TelemetryLine line;
                size_t copy_len = usb->accum_len < TELEMETRY_LINE_MAX - 1 ? usb->accum_len :
                                                                            TELEMETRY_LINE_MAX - 1;
                memcpy(line.text, usb->accum, copy_len);
                line.text[copy_len] = '\0';
                if(strcmp(line.text, "AGY_PING") == 0) {
                    static const uint8_t pong[] = "AGY_PONG\n";
                    furi_hal_cdc_send(TELEMETRY_CDC_IF, (uint8_t*)pong, sizeof(pong) - 1);
                } else {
                    furi_message_queue_put(usb->line_queue, &line, 0);
                }
                usb->accum_len = 0;
            }
        } else if(usb->accum_len < TELEMETRY_LINE_MAX - 1) {
            usb->accum[usb->accum_len++] = c;
        }
    }
}

static CdcCallbacks telemetry_usb_callbacks = {
    .tx_ep_callback = NULL,
    .rx_ep_callback = telemetry_usb_rx_cb,
    .state_callback = telemetry_usb_state_cb,
    .ctrl_line_callback = NULL,
    .config_callback = NULL,
};

static void telemetry_usb_open(TelemetryUsb* usb) {
    if(usb->enabled) {
        return;
    }

    usb->previous = furi_hal_usb_get_config();
    usb->accum_len = 0;
    usb->connected = false;

    furi_hal_usb_unlock();
    if(furi_hal_usb_set_config(&usb_cdc_dual, NULL)) {
        furi_hal_cdc_set_callbacks(TELEMETRY_CDC_IF, &telemetry_usb_callbacks, usb);
        usb->enabled = true;
    }
}

static void telemetry_usb_close(TelemetryUsb* usb) {
    if(!usb->enabled) {
        return;
    }

    furi_hal_cdc_set_callbacks(TELEMETRY_CDC_IF, NULL, NULL);
    furi_hal_usb_set_config(usb->previous, NULL);
    usb->enabled = false;
    usb->connected = false;
    usb->accum_len = 0;
}

TelemetryUsb* telemetry_usb_alloc(FuriMessageQueue* line_queue) {
    TelemetryUsb* usb = malloc(sizeof(TelemetryUsb));
    memset(usb, 0, sizeof(*usb));
    usb->line_queue = line_queue;

    return usb;
}

void telemetry_usb_free(TelemetryUsb* telemetry_usb) {
    telemetry_usb_close(telemetry_usb);
    free(telemetry_usb);
}

void telemetry_usb_set_enabled(TelemetryUsb* telemetry_usb, bool enabled) {
    if(enabled) {
        telemetry_usb_open(telemetry_usb);
    } else {
        telemetry_usb_close(telemetry_usb);
    }
}

void telemetry_usb_ping(TelemetryUsb* telemetry_usb) {
    if(!telemetry_usb->enabled || !telemetry_usb->connected) {
        return;
    }

    static const uint8_t ping[] = "AGY_PING\n";
    furi_hal_cdc_send(TELEMETRY_CDC_IF, (uint8_t*)ping, sizeof(ping) - 1);
}

bool telemetry_usb_is_connected(const TelemetryUsb* telemetry_usb) {
    return telemetry_usb != NULL && telemetry_usb->enabled && telemetry_usb->connected;
}
