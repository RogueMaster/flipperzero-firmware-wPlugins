#pragma once

#include "tpms_proto.h"

typedef struct TpmsEngine TpmsEngine;

typedef void (*TpmsEngineCallback)(const TpmsFrame* frame, void* context);

TpmsEngine* tpms_engine_alloc(TpmsEngineCallback callback, void* context);
void tpms_engine_free(TpmsEngine* engine);
void tpms_engine_reset(TpmsEngine* engine);
void tpms_engine_set_modulation(TpmsEngine* engine, TpmsModulation modulation);
TpmsModulation tpms_engine_get_modulation(const TpmsEngine* engine);
void tpms_engine_feed(TpmsEngine* engine, bool level, uint32_t duration);
