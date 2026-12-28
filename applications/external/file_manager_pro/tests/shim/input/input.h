/* Host-test shim for <input/input.h>. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    InputKeyUp = 0,
    InputKeyDown,
    InputKeyRight,
    InputKeyLeft,
    InputKeyOk,
    InputKeyBack,
    InputKeyStart,
} InputKey;

typedef enum {
    InputTypePress = 0,
    InputTypeRelease,
    InputTypeShort,
    InputTypeLong,
    InputTypeRepeat,
} InputType;

typedef struct {
    InputKey key;
    InputType type;
} InputEvent;
