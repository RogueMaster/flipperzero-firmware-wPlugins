#pragma once

#include <stdbool.h>

#include "irs_decoder.h"

/* Owns the infrared receiver through the HAL and feeds a decoder from its own
 * thread. It has no transmit path. */
typedef struct IrsRx IrsRx;

IrsRx* irs_rx_alloc(IrsDecoder* decoder);
void irs_rx_free(IrsRx* rx); /* stops first */

/* Resets the decoder and starts listening; does nothing when already running.
 * False when another app holds the infrared hardware. UI thread only. */
bool irs_rx_start(IrsRx* rx);

/* Stops the hardware and waits for the thread, so the decoder is free to use
 * once this returns. Does nothing when stopped. UI thread only. */
void irs_rx_stop(IrsRx* rx);

bool irs_rx_is_running(const IrsRx* rx);
