#pragma once

#include <stdbool.h>

#include "action.h"
#include "key_sequence.h"
#include "keymap_key.h"

typedef enum {
    LayoutGestureTap,
    LayoutGestureHold,
    LayoutGestureMAX,
} LayoutGesture;

typedef enum {
    LayoutMarkNone,
    LayoutMarkArrowUp,
    LayoutMarkArrowDown,
    LayoutMarkArrowLeft,
    LayoutMarkArrowRight,
    LayoutMarkPageUp,
    LayoutMarkPageDown,
    LayoutMarkEnter,
    LayoutMarkCommand,
    LayoutMarkVoice,
} LayoutMark;

typedef struct {
    LayoutMark mark;
    const char* text;
} LayoutLabel;

typedef struct {
    Action action;
    KeySequence keys;
    LayoutLabel label;
    bool clears;
} LayoutCell;

typedef struct {
    const char* name;
    LayoutCell cells[KeymapKeyMAX][LayoutGestureMAX];
} Layout;
