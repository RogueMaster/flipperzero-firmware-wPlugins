#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../core/irs_types.h"
#include "irs_samples.h"

/* Turns a stream of pulses into captures, using the firmware's own decoders.
 * Only one thread may feed it at a time: the receiver thread while listening,
 * the UI thread for examples while the receiver is stopped. */
typedef struct IrsDecoder IrsDecoder;

typedef enum {
    IrsDecoderEventPress, /* a new capture: decoded, or unrecognized at end of signal */
    IrsDecoderEventRepeat, /* the same button is still held: repeat_count went up */
    IrsDecoderEventRefresh, /* end of signal: the decoded capture now has all its pulses */
} IrsDecoderEvent;

/* Called on whichever thread feeds the decoder. The capture is only valid
 * during the call. */
typedef void (*IrsDecoderCallback)(const IrsCapture* capture, IrsDecoderEvent event, void* context);

IrsDecoder* irs_decoder_alloc(IrsDecoderCallback callback, void* context);
void irs_decoder_free(IrsDecoder* decoder);

/* Forgets the signal in progress. Nothing may be feeding the decoder. */
void irs_decoder_reset(IrsDecoder* decoder);

/* level true is light on (a mark), as the infrared HAL reports it. */
void irs_decoder_feed(IrsDecoder* decoder, bool level, uint32_t duration_us);

/* The receiver went quiet: the signal is over. */
void irs_decoder_end_signal(IrsDecoder* decoder);

/* Pulses were lost: ignore the rest of this signal rather than misread it. */
void irs_decoder_abandon_signal(IrsDecoder* decoder);

/* Plays a made-up press through the same path as a live signal. */
void irs_decoder_feed_sample(IrsDecoder* decoder, const IrsSample* sample);
