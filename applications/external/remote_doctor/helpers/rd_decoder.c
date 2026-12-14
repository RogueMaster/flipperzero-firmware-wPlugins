#include "rd_decoder.h"

#include <furi.h>
#include <infrared.h>

struct RdDecoder {
    InfraredDecoderHandler* firmware;
    RdSignal signal; /* the signal in progress: too big for any thread's stack */
    bool is_abandoned; /* pulses were lost: wait for the end of the signal */
    RdDecoderCallback callback;
    void* context;
};

static void publish(RdDecoder* decoder, RdDecoderEvent event) {
    decoder->callback(&decoder->signal, event, decoder->context);
}

static void clear_signal(RdDecoder* decoder) {
    rd_signal_reset(&decoder->signal);
    decoder->is_abandoned = false;
    infrared_reset_decoder(decoder->firmware);
}

/* The first full frame names the code. Repeat codes carry none, but they still
 * count as decoded frames: the remote sent them correctly. */
static void handle_message(RdDecoder* decoder, const InfraredMessage* message) {
    RdSignal* signal = &decoder->signal;
    if(signal->decoded_frames < UINT16_MAX) signal->decoded_frames++;
    if(!signal->is_decoded && !message->repeat) {
        strlcpy(
            signal->protocol,
            infrared_get_protocol_name(message->protocol),
            sizeof(signal->protocol));
        signal->is_decoded = true;
        signal->address = message->address;
        signal->command = message->command;
        signal->address_bits = infrared_get_protocol_address_length(message->protocol);
        signal->command_bits = infrared_get_protocol_command_length(message->protocol);
    }
    publish(decoder, RdDecoderEventProgress);
}

RdDecoder* rd_decoder_alloc(RdDecoderCallback callback, void* context) {
    RdDecoder* decoder = malloc(sizeof(RdDecoder));
    memset(decoder, 0, sizeof(RdDecoder));
    decoder->callback = callback;
    decoder->context = context;
    decoder->firmware = infrared_alloc_decoder();
    return decoder;
}

void rd_decoder_free(RdDecoder* decoder) {
    infrared_free_decoder(decoder->firmware);
    free(decoder);
}

void rd_decoder_reset(RdDecoder* decoder) {
    clear_signal(decoder);
}

void rd_decoder_feed(RdDecoder* decoder, bool level, uint32_t duration_us) {
    if(decoder->is_abandoned) return;
    rd_meter_feed(&decoder->signal.meter, level, duration_us);
    const InfraredMessage* message = infrared_decode(decoder->firmware, level, duration_us);
    if(message) handle_message(decoder, message);
}

void rd_decoder_end_signal(RdDecoder* decoder) {
    if(!decoder->is_abandoned) {
        /* Sony frames vary in length, so the firmware only knows one ended now. */
        const InfraredMessage* message = infrared_check_decoder_ready(decoder->firmware);
        if(message) handle_message(decoder, message);
        rd_meter_finish(&decoder->signal.meter);
        if(decoder->signal.meter.frame_count > 0) publish(decoder, RdDecoderEventSignal);
    }
    clear_signal(decoder);
}

void rd_decoder_abandon_signal(RdDecoder* decoder) {
    decoder->is_abandoned = true;
}

void rd_decoder_feed_sample(RdDecoder* decoder, const RdSample* sample) {
    rd_decoder_reset(decoder);
    for(uint16_t i = 0; i < sample->pulse_count; i++) {
        const int32_t pulse = sample->pulses[i];
        rd_decoder_feed(decoder, pulse > 0, pulse > 0 ? (uint32_t)pulse : (uint32_t)-pulse);
    }
    rd_decoder_end_signal(decoder);
}
