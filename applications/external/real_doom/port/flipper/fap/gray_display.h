// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: gray levels on the 1-bit LCD by flashing subframes, see gray_display.c.
#pragma once

#include <gui/gui.h>
#include <stdint.h>

#include "../../platform/fz_graymap.h"

// a darkness level 0..period a pixel: a byte, or 4 bits with FZ_FRAME4
#define GRAY_FRAME_SIZE FZ_GRAY_BYTES

typedef struct {
    uint16_t
        rate100; // subframes per 100 seconds (0.01 Hz steps: must match the LCD's own frame rate)
    uint8_t period; // subframes per cycle = darkest level
    float gamma; // LCD response correction, see platform/fz_graymap.h
} GrayConfig;

typedef struct GrayDisplay GrayDisplay;

// Drawn with the canvas over every subframe (menus, calibration hints).
typedef void (*GrayOverlay)(Canvas* canvas, void* context);

// Takes the screen (direct draw) and starts flashing `frame` with `config`.
GrayDisplay* gray_display_start(Gui* gui, uint8_t* frame, GrayConfig config);
void gray_display_stop(GrayDisplay* display);

void gray_display_set_config(GrayDisplay* display, GrayConfig config);
void gray_display_set_overlay(GrayDisplay* display, GrayOverlay overlay, void* context);
#if defined FZ_RAM_BUILD
// Screenshot mode (DOOM RAM): the frame as a still ordered dither in black and
// white, no flashing grays, so a screen capture (qFlipper) shows the picture whole.
void gray_display_toggle_still(GrayDisplay* display);
#endif

// Subframes actually shown per second, measured.
uint16_t gray_display_actual_rate(GrayDisplay* display);

// Average microseconds per subframe spent building it and sending it to the LCD.
// a subframe's average build, LCD send and spin before it (the waiting
// for the moment the CPU does not get back), over the last second
void gray_display_costs(
    GrayDisplay* display,
    uint32_t* build_us,
    uint32_t* commit_us,
    uint32_t* spin_us);

// How late subframes reached the LCD since the last reset: the worst delay and
// how many were more than 1 ms late (late subframes make the grays drift).
void gray_display_lateness(GrayDisplay* display, uint32_t* worst_us, uint32_t* over_1ms);
void gray_display_lateness_reset(GrayDisplay* display);

void gray_frame_put(uint8_t* frame, int x, int y, uint8_t level);
