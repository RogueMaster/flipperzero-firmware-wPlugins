#pragma once

#include <stdbool.h>

#include "rd_decoder.h"

/* Owns the infrared receiver through the HAL and feeds a decoder from its own
 * thread. It has no transmit path. */
typedef struct RdRx RdRx;

RdRx* rd_rx_alloc(RdDecoder* decoder);
void rd_rx_free(RdRx* rx); /* stops first */

/* Resets the decoder and starts listening; does nothing when already running.
 * False when another app holds the infrared hardware. UI thread only. */
bool rd_rx_start(RdRx* rx);

/* Stops the hardware and waits for the thread, so the decoder is free to use
 * once this returns. Does nothing when stopped. UI thread only. */
void rd_rx_stop(RdRx* rx);

bool rd_rx_is_running(const RdRx* rx);
