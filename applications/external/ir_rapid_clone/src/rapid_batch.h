#pragma once

#include <infrared.h>
#include <stddef.h>
#include <stdint.h>

#define RAPID_MAX_BUTTONS 12

typedef struct {
    const char* title;
    const char* tag;
    const char* const* buttons;
    size_t count;
} RapidPreset;

extern const RapidPreset rapid_presets[];
extern const size_t rapid_preset_count;

typedef enum {
    RapidEmpty,
    RapidParsed,
    RapidRaw,
} RapidSignalType;

typedef struct {
    RapidSignalType type;
    union {
        InfraredMessage message;
        struct {
            uint32_t* timings;
            size_t count;
        } raw;
    };
} RapidSignal;

typedef struct {
    const RapidPreset* preset;
    size_t step;
    RapidSignal slots[RAPID_MAX_BUTTONS];
} RapidBatch;

void rapid_signal_clear(RapidSignal* signal);
void rapid_batch_clear(RapidBatch* batch);
size_t rapid_batch_count(const RapidBatch* batch);
