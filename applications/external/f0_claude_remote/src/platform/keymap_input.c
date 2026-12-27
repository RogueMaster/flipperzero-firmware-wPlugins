#include "keymap_input.h"

static const Button keymap_input_buttons[InputKeyMAX] = {
    [InputKeyUp] = ButtonUp,
    [InputKeyDown] = ButtonDown,
    [InputKeyRight] = ButtonRight,
    [InputKeyLeft] = ButtonLeft,
    [InputKeyOk] = ButtonOk,
    [InputKeyBack] = ButtonBack,
};

static const KeymapEvent keymap_input_events[InputTypeMAX] = {
    [InputTypePress] = KeymapEventPress,
    [InputTypeRelease] = KeymapEventRelease,
    [InputTypeShort] = KeymapEventTap,
    [InputTypeLong] = KeymapEventHold,
    [InputTypeRepeat] = KeymapEventRepeat,
};

Action keymap_input_handle(Keymap* keymap, const InputEvent* event) {
    return keymap_handle(
        keymap, keymap_input_buttons[event->key], keymap_input_events[event->type]);
}
