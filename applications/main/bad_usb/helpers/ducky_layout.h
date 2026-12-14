#pragma once

#include <furi.h>
#include <stdint.h>
#include <stdbool.h>

#define DUCKY_LAYOUT_ROOT EXT_PATH("badusb/assets/layouts")
#define DUCKY_LAYOUT_KEYS 128

// Native 095E .kl: 128 little-endian uint16 HID usages/modifiers, no Unicode index.
// A missing or invalid layout file selects built-in en-US.
bool ducky_layout_load(uint16_t layout[DUCKY_LAYOUT_KEYS], const char* path);
// Script aliases resolve to installed layouts. Failed requests preserve the active table.
bool ducky_layout_language(uint16_t layout[DUCKY_LAYOUT_KEYS], const char* argument);
// This .kl format cannot encode non-ASCII Unicode; reject before typing a line.
bool ducky_layout_ascii_string(const char* text);
