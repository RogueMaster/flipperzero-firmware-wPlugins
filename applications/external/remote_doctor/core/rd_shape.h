#pragma once

#include "rd_types.h"

/* Reads the shape of one frame from its pulses alone: a header (first mark and
 * space, when clearly longer than the rest), then pulse distance (marks alike,
 * spaces in two clusters) or pulse width (spaces alike, marks in two clusters).
 * Tolerates 25 percent jitter. Returns false, with an Unknown coding, when the
 * coding cannot be told. */
bool rd_shape_guess(const int32_t* pulses, uint16_t pulse_count, RdShape* shape);
