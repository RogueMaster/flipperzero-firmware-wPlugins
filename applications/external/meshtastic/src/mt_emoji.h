// The emoji pictures: 16x16, 1 bit, read from the app's assets on the SD card
// (assets/emoji.bin, made by tools/gen_emoji.py). One set for the whole app.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <storage/storage.h>

#define MT_EMOJI_SIZE  16
#define MT_EMOJI_BYTES (MT_EMOJI_SIZE * MT_EMOJI_SIZE / 8)

// Opens the file and reads which emoji it has. Without the file there are none: emoji
// are left out of text, as everything else the fonts cannot draw.
void mt_emoji_init(Storage* storage);
void mt_emoji_deinit(void);

// The picture index of a code point, or -1 (an MtTextEmojiLookup). Any thread.
int32_t mt_emoji_lookup(void* context, uint32_t code_point);
// The code point of a picture; 0 for none.
uint32_t mt_emoji_code_point(uint16_t index);

// A picture as XBM for canvas_draw_xbm, copied to `xbm`. The ones shown lately are kept
// in memory; another is read from the card. Any thread. False when there is none.
bool mt_emoji_picture(uint16_t index, uint8_t xbm[MT_EMOJI_BYTES]);

// Text with emoji pairs (see mt_text.h) back to UTF-8, for the air and for the log.
// Always NUL-terminates; an emoji that does not fit whole is left out with the rest.
size_t mt_emoji_expand(char* dst, size_t dst_size, const char* src);
