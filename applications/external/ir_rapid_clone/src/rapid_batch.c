#include "rapid_batch.h"
#include <stdlib.h>

#define LENGTH(array) (sizeof(array) / sizeof((array)[0]))

static const char* const tv[] =
    {"POWER", "VOL_UP", "VOL_DOWN", "MUTE", "CH_UP", "CH_DOWN", "INPUT", "MENU"};
static const char* const ac[] = {"POWER", "TEMP_UP", "TEMP_DOWN", "MODE", "FAN", "SWING"};
static const char* const projector[] =
    {"POWER", "SOURCE", "MENU", "UP", "DOWN", "LEFT", "RIGHT", "OK", "BACK", "BLANK"};
static const char* const custom[] = {
    "BTN_01",
    "BTN_02",
    "BTN_03",
    "BTN_04",
    "BTN_05",
    "BTN_06",
    "BTN_07",
    "BTN_08",
    "BTN_09",
    "BTN_10",
    "BTN_11",
    "BTN_12"};

_Static_assert(
    LENGTH(tv) <= RAPID_MAX_BUTTONS && LENGTH(ac) <= RAPID_MAX_BUTTONS &&
        LENGTH(projector) <= RAPID_MAX_BUTTONS && LENGTH(custom) <= RAPID_MAX_BUTTONS,
    "Increase RAPID_MAX_BUTTONS to fit the preset");

const RapidPreset rapid_presets[] = {
    {"TV", "TV", tv, LENGTH(tv)},
    {"AC", "AC", ac, LENGTH(ac)},
    {"Projector", "Projector", projector, LENGTH(projector)},
    {"Custom", "Custom", custom, LENGTH(custom)},
};
const size_t rapid_preset_count = LENGTH(rapid_presets);

void rapid_signal_clear(RapidSignal* signal) {
    if(signal->type == RapidRaw) free(signal->raw.timings);
    *signal = (RapidSignal){0};
}

void rapid_batch_clear(RapidBatch* batch) {
    for(size_t i = 0; i < RAPID_MAX_BUTTONS; ++i)
        rapid_signal_clear(&batch->slots[i]);
    *batch = (RapidBatch){0};
}

size_t rapid_batch_count(const RapidBatch* batch) {
    size_t count = 0;
    for(size_t i = 0; i < batch->preset->count; ++i) {
        if(batch->slots[i].type != RapidEmpty) ++count;
    }
    return count;
}
