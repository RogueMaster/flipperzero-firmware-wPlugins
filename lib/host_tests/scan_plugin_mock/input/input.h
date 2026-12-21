#pragma once
typedef enum { InputTypeShort, InputTypeRepeat, InputTypeLong } InputType;
typedef enum {
    InputKeyUp,
    InputKeyDown,
    InputKeyRight,
    InputKeyLeft,
    InputKeyOk,
    InputKeyBack,
} InputKey;
typedef struct {
    InputType type;
    InputKey key;
} InputEvent;
