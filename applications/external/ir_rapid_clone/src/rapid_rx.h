#pragma once

#include "rapid_batch.h"

typedef struct RapidRx RapidRx;

typedef enum {
    RapidRxReady,
    RapidRxCooldown,
    RapidRxCaptured,
    RapidRxLowMemory,
} RapidRxStatus;

RapidRx* rapid_rx_start(void);
void rapid_rx_stop(RapidRx* rx);
void rapid_rx_discard_pending(RapidRx* rx);
RapidRxStatus rapid_rx_poll(RapidRx* rx, RapidSignal* slot);
