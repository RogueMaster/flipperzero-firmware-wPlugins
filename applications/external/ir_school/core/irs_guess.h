#pragma once

#include "irs_profiles.h"

/* What the pulses alone say about a signal no protocol matched. */
typedef struct {
    IrsWire wire; /* header, coding and the bits of the first frame */
    IrsBitShape zero; /* average measured cell for a 0, for the Pulses layer */
    IrsBitShape one;
    uint16_t frame_count; /* bursts separated by long darkness, repeats included */
    bool is_cut_short; /* the first frame had more bits than IrsWire holds */
} IrsGuess;

/* Finds the header (first mark and space, when clearly longer than the rest),
 * then decides between pulse distance (marks alike, spaces in two clusters) and
 * pulse width (spaces alike, marks in two clusters) and reads the first frame.
 * Tolerates 25 percent jitter. Does not try Manchester. Returns false, with an
 * Unknown wire and no bits, when the coding cannot be told. */
bool irs_guess(const IrsCapture* capture, IrsGuess* guess);
