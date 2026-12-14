#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../core/rd_signal.h"
#include "rd_samples.h"

/* Collects one signal at a time (everything between two silences) and decodes
 * it with the firmware's own decoders. Only one thread may feed it at a time:
 * the receiver thread while listening, the UI thread for demo remotes while the
 * receiver is stopped. Listen-only: it holds no encoder. */
typedef struct RdDecoder RdDecoder;

typedef enum {
    RdDecoderEventProgress, /* a frame decoded while the signal goes on */
    RdDecoderEventSignal, /* the signal ended and had at least one frame */
} RdDecoderEvent;

/* Called on whichever thread feeds the decoder. The signal is only valid during
 * the call. */
typedef void (*RdDecoderCallback)(const RdSignal* signal, RdDecoderEvent event, void* context);

RdDecoder* rd_decoder_alloc(RdDecoderCallback callback, void* context);
void rd_decoder_free(RdDecoder* decoder);

/* Forgets the signal in progress. Nothing may be feeding the decoder. */
void rd_decoder_reset(RdDecoder* decoder);

/* level true is light on (a mark), as the infrared HAL reports it. */
void rd_decoder_feed(RdDecoder* decoder, bool level, uint32_t duration_us);

/* The receiver went quiet: the signal is over. */
void rd_decoder_end_signal(RdDecoder* decoder);

/* Pulses were lost: ignore the rest of this signal rather than misjudge it. */
void rd_decoder_abandon_signal(RdDecoder* decoder);

/* Plays a made-up signal through the same path as a live one. */
void rd_decoder_feed_sample(RdDecoder* decoder, const RdSample* sample);
