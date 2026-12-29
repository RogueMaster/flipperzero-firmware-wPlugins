#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <furi_hal_usb_hid.h>

// Symbols are stored in one byte: ASCII as it is, or this bit plus the index of
// a glyph. 0 means that the key shows nothing.
#define HID_KEYBOARD_SYMBOL_GLYPH 0x80

#define HID_KEYBOARD_GLYPH_WIDTH  8
#define HID_KEYBOARD_GLYPH_HEIGHT 11

// What the Shift key on the screen switches between
typedef enum {
    HidKeyboardLevelNormal,
    HidKeyboardLevelShift,
    HidKeyboardLevelAltGr,
    HidKeyboardLevelCount,
} HidKeyboardLevel;

typedef struct {
    // Unicode character, or the accent for an accent key
    uint16_t character;
    uint8_t rows[HID_KEYBOARD_GLYPH_HEIGHT];
} HidKeyboardGlyph;

// What each key shows, indexed by its HID code
typedef struct {
    uint8_t keys[HID_KEYBOARD_SLASH + 1][HidKeyboardLevelCount];
    uint8_t iso_key[HidKeyboardLevelCount]; // HID_KEYBOARD_NONUS_BACKSLASH
    bool has_iso_key;
    bool has_alt_gr;
} HidKeyboardSymbols;

// Whether a key of the on-screen keyboard types a character. Space does not count,
// as it is the same on every level.
bool hid_keyboard_is_character_key(uint8_t key);

// Work out what the keys show. "layout" is the table from a .kl file (HID codes
// indexed by character) and "path" is the path of that file. Without a layout,
// this is a US keyboard and path is not used.
void hid_keyboard_symbols_load(
    HidKeyboardSymbols* symbols,
    const uint16_t* layout,
    const char* path);

// Get the symbol of a key, or 0
uint8_t hid_keyboard_symbols_get(
    const HidKeyboardSymbols* symbols,
    uint8_t key,
    HidKeyboardLevel level);

// Get the HID code with modifiers that types what a key shows
uint16_t hid_keyboard_symbols_get_code(
    const HidKeyboardSymbols* symbols,
    const uint16_t* layout,
    uint8_t key,
    HidKeyboardLevel level);

const HidKeyboardGlyph* hid_keyboard_get_glyph(uint8_t symbol);
