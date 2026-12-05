#include "ss_decoder.h"

#include <furi.h>
#include <stdatomic.h>
#include <flipper_format/flipper_format.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/protocols/base.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/registry.h>
#include <lib/subghz/subghz_protocol_registry.h>

#include "../core/ss_capture.h"
#include "../core/ss_dedupe.h"
#include "../core/ss_pulse_ring.h"

#define KEY_BYTES     8
#define BITS_PER_BYTE 8
#define PRESET_NAME   "AM650"

/* Security+ 2.0 splits its code over two packets and only the last is the key. */
#define FIRST_PACKET_FIELD "Secplus_packet_1"

/* Some custom firmwares append fields to SubGhzRadioPreset and read them when
 * serializing. The zeroed tail keeps those reads inside our own memory. */
typedef struct {
    SubGhzRadioPreset preset;
    uint8_t firmware_extension[32];
} PaddedPreset;

struct SsDecoder {
    SubGhzEnvironment* environment;
    SubGhzReceiver* receiver;
    FlipperFormat* serialized;
    PaddedPreset padded_preset;
    FuriMutex* mutex; /* guards ring: fed by the radio thread, copied by the UI thread */
    SsPulseRing ring;
    SsDedupe dedupe;
    atomic_uint frame_count; /* written by the radio thread, read by the UI thread */
    SsCapture capture; /* too big for the radio thread's stack */
    SsDecodedCallback callback;
    void* context;
};

static SsKind kind_from_protocol(const SubGhzProtocol* protocol) {
    switch(protocol->type) {
    case SubGhzProtocolTypeStatic:
        return SsKindFixed;
    case SubGhzProtocolTypeDynamic:
        return SsKindRolling;
    default:
        return SsKindUnknown;
    }
}

static bool read_uint32(FlipperFormat* format, const char* name, uint32_t* value) {
    return flipper_format_rewind(format) && flipper_format_read_uint32(format, name, value, 1);
}

/* The decoder structs are private to the firmware; its saved-file form is the
 * public way to get at the key. */
static bool read_decoded_fields(SsDecoder* decoder, SubGhzProtocolDecoderBase* decoder_base) {
    FlipperFormat* format = decoder->serialized;
    SsCapture* capture = &decoder->capture;
    uint8_t key_bytes[KEY_BYTES];
    uint32_t bit_count = 0;

    if(subghz_protocol_decoder_base_serialize(
           decoder_base, format, &decoder->padded_preset.preset) != SubGhzProtocolStatusOk)
        return false;
    if(!read_uint32(format, "Bit", &bit_count)) return false;
    if(!flipper_format_rewind(format) ||
       !flipper_format_read_hex(format, "Key", key_bytes, KEY_BYTES))
        return false;

    uint64_t key = 0;
    for(size_t i = 0; i < KEY_BYTES; i++)
        key = (key << BITS_PER_BYTE) | key_bytes[i];
    ss_capture_set_key(capture, bit_count, key);
    if(flipper_format_key_exist(format, FIRST_PACKET_FIELD)) capture->key_is_partial = true;
    return true;
}

static void on_protocol_decoded(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    UNUSED(receiver);
    SsDecoder* decoder = context;
    SsCapture* capture = &decoder->capture;

    if(!read_decoded_fields(decoder, decoder_base)) return;
    atomic_fetch_add(&decoder->frame_count, 1);
    strlcpy(capture->protocol, decoder_base->protocol->name, sizeof(capture->protocol));
    if(!ss_dedupe_is_new(&decoder->dedupe, capture->protocol, capture->key, furi_get_tick()))
        return;

    capture->kind = kind_from_protocol(decoder_base->protocol);
    capture->frequency_hz = decoder->padded_preset.preset.frequency;
    ss_pulse_ring_copy_to(&decoder->ring, capture);
    decoder->callback(capture, decoder->context);
}

static void create_receiver(SsDecoder* decoder) {
    decoder->receiver = subghz_receiver_alloc_init(decoder->environment);
    subghz_receiver_set_filter(decoder->receiver, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(decoder->receiver, on_protocol_decoded, decoder);
}

SsDecoder* ss_decoder_alloc(SsDecodedCallback callback, void* context) {
    SsDecoder* decoder = malloc(sizeof(SsDecoder));
    memset(decoder, 0, sizeof(SsDecoder));
    decoder->callback = callback;
    decoder->context = context;
    decoder->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    decoder->serialized = flipper_format_string_alloc();
    decoder->padded_preset.preset.name = furi_string_alloc_set(PRESET_NAME);

    decoder->environment = subghz_environment_alloc();
    subghz_environment_set_came_atomo_rainbow_table_file_name(
        decoder->environment, SUBGHZ_CAME_ATOMO_DIR_NAME);
    subghz_environment_set_alutech_at_4n_rainbow_table_file_name(
        decoder->environment, SUBGHZ_ALUTECH_AT_4N_DIR_NAME);
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(
        decoder->environment, SUBGHZ_NICE_FLOR_S_DIR_NAME);
    subghz_environment_set_protocol_registry(decoder->environment, &subghz_protocol_registry);

    create_receiver(decoder);
    return decoder;
}

void ss_decoder_free(SsDecoder* decoder) {
    subghz_receiver_free(decoder->receiver);
    subghz_environment_free(decoder->environment);
    furi_string_free(decoder->padded_preset.preset.name);
    flipper_format_free(decoder->serialized);
    furi_mutex_free(decoder->mutex);
    free(decoder);
}

void ss_decoder_reset(SsDecoder* decoder) {
    /* The firmware's KeeLoq decoder stays silent when a key equals the last one
     * it decoded, and its reset keeps that key. Only a new receiver forgets it. */
    subghz_receiver_free(decoder->receiver);
    create_receiver(decoder);
    ss_pulse_ring_reset(&decoder->ring);
    ss_dedupe_reset(&decoder->dedupe);
}

void ss_decoder_set_frequency(SsDecoder* decoder, uint32_t frequency_hz) {
    decoder->padded_preset.preset.frequency = frequency_hz;
}

void ss_decoder_feed(SsDecoder* decoder, bool level, uint32_t duration_us) {
    furi_mutex_acquire(decoder->mutex, FuriWaitForever);
    ss_pulse_ring_push(&decoder->ring, level, duration_us);
    furi_mutex_release(decoder->mutex);
    subghz_receiver_decode(decoder->receiver, level, duration_us);
}

void ss_decoder_feed_sample(SsDecoder* decoder, const SsSample* sample) {
    for(uint16_t i = 0; i < sample->pulse_count; i++) {
        const int32_t pulse = sample->pulses[i];
        ss_decoder_feed(decoder, pulse > 0, pulse > 0 ? pulse : -pulse);
    }
}

uint32_t ss_decoder_get_frame_count(const SsDecoder* decoder) {
    return atomic_load(&decoder->frame_count);
}

void ss_decoder_snapshot(SsDecoder* decoder, SsCapture* capture) {
    strlcpy(capture->protocol, SS_PROTOCOL_UNRECOGNIZED, sizeof(capture->protocol));
    capture->kind = SsKindUnknown;
    capture->frequency_hz = decoder->padded_preset.preset.frequency;
    ss_capture_set_key(capture, 0, 0);
    furi_mutex_acquire(decoder->mutex, FuriWaitForever);
    ss_pulse_ring_copy_to(&decoder->ring, capture);
    furi_mutex_release(decoder->mutex);
}
