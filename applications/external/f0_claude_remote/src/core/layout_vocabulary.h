#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "keymap_key.h"
#include "layout.h"
#include "transport_key.h"

/* Each answers whether a value is a word of its kind, its letters in either case, and writes what
 * it names only then. */
bool layout_vocabulary_button(const char* value, KeymapKey* button);

bool layout_vocabulary_gesture(const char* value, LayoutGesture* gesture);

bool layout_vocabulary_voice(const char* value);

bool layout_vocabulary_next_layout(const char* value);

/* Names a space apart, written from `keys` on: false at a name it does not take or past `room`
 * keys, those before it written. */
bool layout_vocabulary_keys(const char* value, TransportKey* keys, size_t room, size_t* count);

bool layout_vocabulary_mark(const char* value, LayoutMark* mark);

/* Printable ASCII, a byte at least, its letters as written. */
bool layout_vocabulary_text(const char* value);
