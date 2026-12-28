/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Turns a phrase into a WAV file: 16-bit mono at the chip's own 10,040 Hz, scaled to its peak, with
 * none of the loudness or treble processing meant for the Flipper's piezo. Plain C, so it also
 * builds on a PC. */
#pragma once
#include "d6.h"

#define WAV_HEADER 44

/* Receives the file in order, in pieces. Returns false to stop (write failed, or cancelled). */
typedef bool (*WavWrite)(void* ctx, const void* data, uint32_t bytes);

/* Synthesizes twice, once to find the length and peak, then to write, so it only needs about 2 KB of
 * heap however long the phrase is. ti: see D6Synth. Returns false if write did. */
bool wav_export(
    const uint8_t* bits,
    uint32_t nbits,
    const D6Phrase* p,
    bool ti,
    WavWrite write,
    void* ctx);
