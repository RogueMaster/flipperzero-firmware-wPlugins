/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Gives up to max samples (unsigned 8-bit, 128 = silence); fewer only at the end. */
typedef uint32_t (*CpPcm)(void* ctx, uint8_t* pcm, uint32_t max);

/* Plays 8-bit PCM on the piezo at the CommTech rate (10.04 kHz, 20 kHz carrier as on the real
 * reader), or at 20.08 kHz (for 2x-upsampled PCM). Asks for the samples while playing, a fifth to
 * two fifths of a second ahead. Blocks until done, or until *stop becomes true (stop may be NULL).
 * Returns false if the speaker is taken or the memory (4 KB) isn't there. */
bool cp_player_play(CpPcm read, void* ctx, bool double_rate, volatile bool* stop);
