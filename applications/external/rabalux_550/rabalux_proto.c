#include "rabalux_proto.h"

static const char* const button_names[RABALUX_BUTTON_COUNT] = {
    "On",      "Music",       "Off", //
    "Dim -",   "Mode +",      "Dim +", //
    "Speed +", "Auto",        "Speed -", //
    "Pink",    "Mode -",      "Purple", //
    "Red",     "Green",       "Dark blue", //
    "Orange",  "Light green", "Blue", //
    "White",   "Yellow",      "Light blue",
};

const char* rabalux_button_name(uint8_t index) {
    return index < RABALUX_BUTTON_COUNT ? button_names[index] : "";
}

uint32_t rabalux_button_code(uint8_t index) {
    return ((uint32_t)RABALUX_ADDRESS << 8) | (index + 1);
}

uint32_t rabalux_encode_step(uint32_t code, uint8_t step, bool* level) {
    const uint8_t bit = step / 2;
    *level = (step % 2) == 0;
    if(bit >= 24) return *level ? RABALUX_TE : RABALUX_TE * 30;
    const bool one = (code >> (23 - bit)) & 1;
    return (one == *level) ? RABALUX_TE * 3 : RABALUX_TE;
}
