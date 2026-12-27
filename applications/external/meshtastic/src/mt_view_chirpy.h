// Chirpy, Meshtastic's mascot, keeping you company on the screens that wait for something.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <gui/canvas.h>

#define MT_CHIRPY_WIDTH      42
// The left edge that puts Chirpy against the right side of the screen. He is as
// tall as the screen nearly, and takes the right end of the header too.
#define MT_CHIRPY_X          (128 - MT_CHIRPY_WIDTH)
// Text beside Chirpy has this much width.
#define MT_CHIRPY_TEXT_WIDTH (MT_CHIRPY_X - 3)
// A screen that shows Chirpy redraws this often to keep the animation going.
#define MT_CHIRPY_FRAME_MS   200

// His mood follows the mesh (the app sets it): asleep when it is quiet, excited on a direct
// message or a friend nearby, sulking when there is no radio. It shows in how he moves and
// in what is drawn beside him; his picture itself is the design repository's, unchanged.
typedef enum {
    MtChirpyContent,
    MtChirpyAsleep,
    MtChirpyExcited,
    MtChirpySulking,
} MtChirpyMood;

extern MtChirpyMood mt_chirpy_mood;
// In a plugin: the app's mood, followed instead of the plugin's own copy.
extern const MtChirpyMood* mt_chirpy_mood_from;

// Draws Chirpy with his left edge at x, bobbing with the clock. `chirping` adds radio waves
// from his antenna: something is on the air (a sync in progress).
void mt_view_chirpy_draw(Canvas* canvas, int32_t x, bool chirping);
