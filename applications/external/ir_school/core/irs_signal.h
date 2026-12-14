#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "irs_types.h"

/* Longer than any header space a known protocol uses (Samsung's 4.5 ms) and far
 * longer than any data space, yet shorter than the 6.6 ms Sony leaves after its
 * longest frame. Darkness this long ends a frame. */
#define IRS_FRAME_GAP_MIN_US 6000

/* True for darkness long enough to sit between two frames. */
bool irs_is_frame_gap(int32_t pulse);

/* Repeats of a held button, given how many frames (or repeat codes) of one code
 * arrived and how many every press sends anyway: Sony sends 3 even for a tap,
 * so only a 4th frame means the button is held. frames_per_press is the
 * firmware's infrared_get_protocol_min_repeat_count; 0 counts as 1. */
uint16_t irs_hold_repeats(uint16_t frames_per_press, uint16_t frames_seen);

/* Index of the first pulse of the last frame in pulses[0, pulse_count): the
 * pulse after the last frame gap. A gap at the very end closes that frame, so
 * it is skipped. 0 when there is no earlier gap. */
uint16_t irs_last_frame_start(const int32_t* pulses, uint16_t pulse_count);

/* Drops the pulses before first, so the capture starts there. */
void irs_keep_pulses_from(IrsCapture* capture, uint16_t first);
