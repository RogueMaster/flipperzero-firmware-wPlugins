// SPDX-License-Identifier: GPL-3.0-only
// The last frame drawn, kept. The firmware redraws the screen eight times a second or so
// whether or not anything on it changed, and a screen of text costs half a million cycles
// or more to draw. A screen whose key (a hash of all it shows) is the one it was last drawn
// with gets its last frame back instead: a 1 KB copy.
#pragma once

#include <gui/canvas.h>
#include <stdbool.h>
#include <stdint.h>

// Which screen a frame is of: a key is only ever compared with its own screen's.
typedef enum {
    MtFrameNone,
    MtFrameConnect,
    MtFrameMessages,
    MtFrameMessage,
    MtFrameNodes,
    MtFrameNode,
} MtFrameScreen;

// The kept frame back on the canvas, when it is of this screen with this key.
bool mt_frame_reuse(Canvas* canvas, MtFrameScreen screen, uint32_t key);

// Keep what is on the canvas now, as this screen with this key.
void mt_frame_keep(Canvas* canvas, MtFrameScreen screen, uint32_t key);

// Drop it: a screen coming on draws afresh (a setting may have changed what it looks like).
void mt_frame_forget(void);
