// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#pragma once

#include <input/input.h>

typedef enum {
    RadioRaDetailInputOther,
    RadioRaDetailInputConsume,
    RadioRaDetailInputPrevious,
    RadioRaDetailInputNext,
    RadioRaDetailInputOn,
    RadioRaDetailInputOff,
} RadioRaDetailInput;

static inline RadioRaDetailInput radiora_detail_input(const InputEvent* event) {
    if(event->key != InputKeyUp && event->key != InputKeyDown) {
        return RadioRaDetailInputOther;
    }
    if(event->type == InputTypeLong) {
        return event->key == InputKeyUp ? RadioRaDetailInputOn : RadioRaDetailInputOff;
    }
    if(event->type == InputTypeShort) {
        return event->key == InputKeyUp ? RadioRaDetailInputPrevious : RadioRaDetailInputNext;
    }
    if(event->type == InputTypeRepeat) {
        return RadioRaDetailInputConsume;
    }
    return RadioRaDetailInputOther;
}
