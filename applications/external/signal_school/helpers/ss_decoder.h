#pragma once

#include "../core/ss_types.h"
#include "ss_samples.h"

/* Turns a stream of pulses into captures, using the firmware's own decoders. */
typedef struct SsDecoder SsDecoder;

/* Called once per new press, on whichever thread feeds the decoder. The capture
 * is only valid during the call. */
typedef void (*SsDecodedCallback)(const SsCapture* capture, void* context);

SsDecoder* ss_decoder_alloc(SsDecodedCallback callback, void* context);
void ss_decoder_free(SsDecoder* decoder);

/* Forgets everything heard so far. Nothing may be feeding the decoder. */
void ss_decoder_reset(SsDecoder* decoder);
void ss_decoder_set_frequency(SsDecoder* decoder, uint32_t frequency_hz);

void ss_decoder_feed(SsDecoder* decoder, bool level, uint32_t duration_us);
void ss_decoder_feed_sample(SsDecoder* decoder, const SsSample* sample);

/* Goes up with every decoded frame, repeats included. Any thread. */
uint32_t ss_decoder_get_frame_count(const SsDecoder* decoder);

/* Copies the latest raw pulses as an unrecognized capture. Safe while feeding. */
void ss_decoder_snapshot(SsDecoder* decoder, SsCapture* capture);
