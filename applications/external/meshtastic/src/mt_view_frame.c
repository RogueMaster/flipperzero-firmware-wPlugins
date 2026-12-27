// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_frame.h"
#include "mt_prof.h"

#include <string.h>

#define MT_FRAME_SIZE (128 * 64 / 8)

// One frame will do: one screen is on at a time. Drawing is the GUI thread's alone; forget
// comes from the app's thread, as a screen comes on.
static uint8_t mt_frame[MT_FRAME_SIZE];
static volatile MtFrameScreen mt_frame_screen = MtFrameNone;
static uint32_t mt_frame_key;

bool mt_frame_reuse(Canvas* canvas, MtFrameScreen screen, uint32_t key) {
    if(screen == MtFrameNone || screen != mt_frame_screen || key != mt_frame_key) return false;
    if(canvas_get_buffer_size(canvas) != MT_FRAME_SIZE) return false;
    memcpy(canvas_get_buffer(canvas), mt_frame, MT_FRAME_SIZE);
    mt_prof_end(MtProfFrameReuse, mt_prof_start());
    return true;
}

void mt_frame_keep(Canvas* canvas, MtFrameScreen screen, uint32_t key) {
    if(canvas_get_buffer_size(canvas) != MT_FRAME_SIZE) return;
    mt_frame_screen = MtFrameNone; // while it is half copied
    memcpy(mt_frame, canvas_get_buffer(canvas), MT_FRAME_SIZE);
    mt_frame_key = key;
    mt_frame_screen = screen;
}

void mt_frame_forget(void) {
    mt_frame_screen = MtFrameNone;
}
