#include "tpms_subghz_protocol.h"

#include <string.h>

typedef struct {
    SubGhzProtocolDecoderBase base;
    TPMSBlockGeneric generic;
    TpmsEngine* engine;
    uint8_t last_hash;
} TPMSProtocolDecoderEngine;

const SubGhzProtocolDecoder tpms_protocol_engine_decoder = {
    .alloc = tpms_protocol_decoder_engine_alloc,
    .free = tpms_protocol_decoder_engine_free,
    .feed = tpms_protocol_decoder_engine_feed,
    .reset = tpms_protocol_decoder_engine_reset,
    .get_hash_data = tpms_protocol_decoder_engine_get_hash_data,
    .serialize = tpms_protocol_decoder_engine_serialize,
    .deserialize = tpms_protocol_decoder_engine_deserialize,
    .get_string = tpms_protocol_decoder_engine_get_string,
};

const SubGhzProtocolEncoder tpms_protocol_engine_encoder = {
    .alloc = NULL,
    .free = NULL,
    .deserialize = NULL,
    .stop = NULL,
    .yield = NULL,
};

const SubGhzProtocol tpms_protocol_engine = {
    .name = TPMS_PROTOCOL_ENGINE_NAME,
    .type = SubGhzProtocolTypeStatic,
    .flag = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
            SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable,
    .decoder = &tpms_protocol_engine_decoder,
    .encoder = &tpms_protocol_engine_encoder,
};

static void tpms_protocol_engine_on_frame(const TpmsFrame* frame, void* context) {
    TPMSProtocolDecoderEngine* instance = context;
    TPMSBlockGeneric* generic = &instance->generic;

    generic->protocol_name = frame->model_override ? frame->model_override :
                                                     tpms_protocols[frame->protocol].label;
    generic->id = frame->id;
    generic->data_count_bit = frame->bit_count;

    uint64_t packed = 0;
    const uint8_t pack_len = frame->raw_len > 8 ? 8 : frame->raw_len;
    for(uint8_t i = 0; i < pack_len; i++) {
        packed = (packed << 8) | frame->raw[i];
    }
    generic->data = packed;

    if(frame->have & TPMS_HAS_BATTERY) {
        generic->battery_low = (frame->have & TPMS_BATTERY_LOW) ? 1 : 0;
    } else {
        generic->battery_low = TPMS_NO_BATT;
    }

    if(frame->have & TPMS_HAS_PRESSURE) {
        generic->pressure = (float)frame->pressure_kpa_x100 / 10000.0f;
    } else {
        generic->pressure = TPMS_NO_PRESSURE;
    }

    if(frame->have & TPMS_HAS_TEMP) {
        generic->temperature = (float)frame->temperature_c;
    } else {
        generic->temperature = TPMS_NO_TEMP;
    }

    uint8_t hash = frame->protocol;
    for(uint8_t i = 0; i < frame->raw_len; i++) {
        hash = (uint8_t)((hash * 31U) ^ frame->raw[i]);
    }
    instance->last_hash = hash;

    if(instance->base.callback) {
        instance->base.callback(&instance->base, instance->base.context);
    }
}

void* tpms_protocol_decoder_engine_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    TPMSProtocolDecoderEngine* instance = calloc(1, sizeof(TPMSProtocolDecoderEngine));
    furi_check(instance);
    instance->base.protocol = &tpms_protocol_engine;
    instance->generic.protocol_name = TPMS_PROTOCOL_ENGINE_NAME;
    instance->generic.battery_low = TPMS_NO_BATT;
    instance->generic.pressure = TPMS_NO_PRESSURE;
    instance->generic.temperature = TPMS_NO_TEMP;
    instance->engine = tpms_engine_alloc(tpms_protocol_engine_on_frame, instance);
    furi_check(instance->engine);
    return instance;
}

void tpms_protocol_decoder_engine_free(void* context) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    tpms_engine_free(instance->engine);
    free(instance);
}

void tpms_protocol_decoder_engine_reset(void* context) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    tpms_engine_reset(instance->engine);
}

void tpms_protocol_decoder_engine_feed(void* context, bool level, uint32_t duration) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    tpms_engine_feed(instance->engine, level, duration);
}

uint8_t tpms_protocol_decoder_engine_get_hash_data(void* context) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    return instance->last_hash;
}

SubGhzProtocolStatus tpms_protocol_decoder_engine_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    return tpms_block_generic_serialize(&instance->generic, flipper_format, preset);
}

SubGhzProtocolStatus
    tpms_protocol_decoder_engine_deserialize(void* context, FlipperFormat* flipper_format) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    return tpms_block_generic_deserialize(&instance->generic, flipper_format);
}

void tpms_protocol_decoder_engine_get_string(void* context, FuriString* output) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    furi_string_printf(
        output,
        "%s\r\n"
        "Id:0x%08lX\r\n"
        "Bat:%d\r\n"
        "Temp:%2.0f C Bar:%2.1f",
        instance->generic.protocol_name,
        instance->generic.id,
        instance->generic.battery_low,
        (double)instance->generic.temperature,
        (double)instance->generic.pressure);
}

void tpms_protocol_decoder_engine_set_modulation(void* context, TpmsModulation modulation) {
    furi_assert(context);
    TPMSProtocolDecoderEngine* instance = context;
    tpms_engine_set_modulation(instance->engine, modulation);
}
