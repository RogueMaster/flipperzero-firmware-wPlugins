// Text for a 128x64 screen: names the fonts can draw, and how long ago.
// Pure C with no Flipper dependencies, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// A node counts as online when it was heard within this time (as in the phone apps).
#define MT_ONLINE_SECONDS (2 * 60 * 60)

// Copies src without what the Flipper's fonts cannot draw: only printable ASCII is kept
// (an emoji short name leaves nothing), runs of spaces become one, and the ends are trimmed.
// Always NUL-terminates. Returns the length written.
size_t mt_text_ascii(char* dst, size_t dst_size, const char* src);

// A list in one string, as the radio keeps its canned messages: "Hi|Bye|Yes". Empty items
// ("a||b", a leading or trailing separator) do not count.
uint16_t mt_text_list_count(const char* list, char separator);
// Copies item `index` (0-based) to dst, cut to fit. Returns false when there is no such item.
bool mt_text_list_item(const char* list, char separator, uint16_t index, char* dst, size_t dst_size);

// How long ago `then` was, seen from `now` (both epoch seconds): "now", "5m", "3h", "2d".
// "-" when it was never heard (then == 0). A `then` ahead of `now` is "now".
void mt_text_age(char* dst, size_t dst_size, uint32_t now, uint32_t then);

// v with `places` decimals (0-3), rounded half away from zero: "3.5", "-0.2", "12". A plus
// sign on positive values (and zero) when `plus`. As printf's "%.1f" would, but without
// doubles, which on a Flipper are done in software by 2 KB of code in the app's RAM.
void mt_text_fixed(char* dst, size_t dst_size, float v, uint8_t places, bool plus);

// ---- emoji
//
// Text for the screen is printable ASCII, and where the app has a picture for an emoji,
// two bytes with their top bits set that hold the picture's index (14 bits): 0x80 | high
// seven, 0x80 | low seven. Such a pair is never split.

#define MT_TEXT_EMOJI_MAX 0x3FFF

// Says which picture a code point has: its index, or -1 for none.
typedef int32_t (*MtTextEmojiLookup)(void* context, uint32_t code_point);

// Like mt_text_ascii, but an emoji the lookup knows stays, as its pair. What only shapes
// another emoji (variation selectors, skin tones, joiners) and everything else that is not
// ASCII is left out. The result is never longer than src, so it may be made in place.
size_t mt_text_emoji(
    char* dst,
    size_t dst_size,
    const char* src,
    MtTextEmojiLookup lookup,
    void* context);

// Whether an emoji pair starts at text, and which picture it is.
bool mt_text_emoji_at(const char* text, uint16_t* index);
// Whether there is one anywhere in the first len bytes.
bool mt_text_has_emoji(const char* text, size_t len);

// Writes a code point as UTF-8 (4 bytes at most, no NUL). Returns the bytes written.
size_t mt_text_utf8_put(char* dst, uint32_t code_point);

// Whether a Detection Sensor's message is its routine state report ("<name> state: 1", which
// the firmware sends on a timer) and not an alert ("<name> detected"). Not NUL-terminated.
bool mt_text_is_sensor_state(const uint8_t* payload, size_t len);

// ---- templates: canned messages with live values, filled in as they are sent

typedef struct {
    const char* time; // "14:05"
    const char* battery; // "87%"
    const char* snr; // "-7.5dB"
    const char* nodes; // "41"
} MtTextTemplateValues;

// Copies src with {time}, {battery}, {snr} and {nodes} replaced by their values (NULL or
// "" for one not known gives "?"). Anything else in braces is left as it is. Always
// NUL-terminates; returns the length written.
size_t
    mt_text_template(char* dst, size_t dst_size, const char* src, const MtTextTemplateValues* v);
