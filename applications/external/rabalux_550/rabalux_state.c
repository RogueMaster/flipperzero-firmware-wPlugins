#include "rabalux_state.h"
#include "rabalux_proto.h"

#include <stdio.h>

// Button indexes
enum {
    ButtonOn = RABALUX_BUTTON_ON,
    ButtonMusic = 1,
    ButtonOff = 2,
    ButtonDimDown = 3,
    ButtonModeUp = 4,
    ButtonDimUp = 5,
    ButtonSpeedUp = 6,
    ButtonAuto = 7,
    ButtonSpeedDown = 8,
    ButtonPink = 9,
    ButtonModeDown = 10,
    ButtonPurple = 11,
    ButtonRed = 12,
};

void rabalux_state_reset(RabaluxState* state) {
    state->brightness = (RabaluxRange){1, RABALUX_BRIGHTNESS_LEVELS};
    state->speed = (RabaluxRange){1, RABALUX_SPEED_LEVELS};
    state->mode = RABALUX_MODE_UNKNOWN;
    state->off = false;
}

static bool range_is_valid(RabaluxRange range, uint8_t levels) {
    return range.min >= 1 && range.min <= range.max && range.max <= levels;
}

bool rabalux_state_is_valid(const RabaluxState* state) {
    return range_is_valid(state->brightness, RABALUX_BRIGHTNESS_LEVELS) &&
           range_is_valid(state->speed, RABALUX_SPEED_LEVELS) &&
           (state->mode <= RABALUX_MODES || state->mode == RABALUX_MODE_UNKNOWN);
}

// It is not known whether a lamp that is off reacts, so then both results stay possible
static void range_up(RabaluxRange* range, uint8_t levels, bool off) {
    if(range->max < levels) range->max++;
    if(!off && range->min < levels) range->min++;
}

static void range_down(RabaluxRange* range, bool off) {
    if(range->min > 1) range->min--;
    if(!off && range->max > 1) range->max--;
}

static uint8_t mode_step(uint8_t mode, bool up) {
    if(mode == RABALUX_MODE_UNKNOWN) return mode;
    if(up) return mode % RABALUX_MODES + 1;
    return mode > 1 ? mode - 1 : RABALUX_MODES;
}

void rabalux_state_update(RabaluxState* state, uint8_t index) {
    switch(index) {
    case ButtonOn:
        state->off = false;
        return;
    case ButtonOff:
        state->off = true;
        return;
    case ButtonDimUp:
        range_up(&state->brightness, RABALUX_BRIGHTNESS_LEVELS, state->off);
        return;
    case ButtonDimDown:
        range_down(&state->brightness, state->off);
        return;
    case ButtonSpeedUp:
        range_up(&state->speed, RABALUX_SPEED_LEVELS, state->off);
        return;
    case ButtonSpeedDown:
        range_down(&state->speed, state->off);
        return;
    case ButtonModeUp:
    case ButtonModeDown:
        state->mode = mode_step(state->mode, index == ButtonModeUp);
        break;
    case ButtonMusic:
        state->mode = RABALUX_MODE_UNKNOWN;
        break;
    case ButtonAuto:
        state->mode = RABALUX_MODE_AUTO;
        break;
    case ButtonPink:
        state->mode = 10;
        break;
    case ButtonPurple:
        state->mode = 11;
        break;
    default: // Red to Light blue are modes 1 to 9
        state->mode = index - ButtonRed + 1;
        break;
    }
    if(state->off) state->mode = RABALUX_MODE_UNKNOWN;
}

void rabalux_state_title(const RabaluxState* state, uint8_t index, char* text, size_t size) {
    const char* name = rabalux_button_name(index);
    const RabaluxRange* range = NULL;
    uint8_t levels = 0;
    if(index == ButtonDimUp || index == ButtonDimDown) {
        range = &state->brightness;
        levels = RABALUX_BRIGHTNESS_LEVELS;
    } else if(index == ButtonSpeedUp || index == ButtonSpeedDown) {
        range = &state->speed;
        levels = RABALUX_SPEED_LEVELS;
    }

    if(range && range->min == range->max) {
        snprintf(text, size, "%s %u/%u?", name, range->min, levels);
    } else if(
        (index == ButtonModeUp || index == ButtonModeDown) && state->mode >= 1 &&
        state->mode <= RABALUX_MODES) {
        snprintf(text, size, "%s %u?", name, state->mode);
    } else {
        snprintf(text, size, "%s", name);
    }
}
