#pragma once

#include <lib/subghz/protocols/base.h>
#include "tpms_generic.h"
#include "tpms_engine.h"

#define TPMS_PROTOCOL_ENGINE_NAME "TPMS Engine"

extern const SubGhzProtocolDecoder tpms_protocol_engine_decoder;
extern const SubGhzProtocolEncoder tpms_protocol_engine_encoder;
extern const SubGhzProtocol tpms_protocol_engine;

void* tpms_protocol_decoder_engine_alloc(SubGhzEnvironment* environment);
void tpms_protocol_decoder_engine_free(void* context);
void tpms_protocol_decoder_engine_reset(void* context);
void tpms_protocol_decoder_engine_feed(void* context, bool level, uint32_t duration);
uint8_t tpms_protocol_decoder_engine_get_hash_data(void* context);
SubGhzProtocolStatus tpms_protocol_decoder_engine_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset);
SubGhzProtocolStatus
    tpms_protocol_decoder_engine_deserialize(void* context, FlipperFormat* flipper_format);
void tpms_protocol_decoder_engine_get_string(void* context, FuriString* output);

void tpms_protocol_decoder_engine_set_modulation(void* context, TpmsModulation modulation);
