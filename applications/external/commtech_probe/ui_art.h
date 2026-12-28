/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* The animated screens: scanning, failed read, playing, emulating. */
#include <gui/view.h>

typedef enum {
    ArtScan,
    ArtFailed, /* has a Scan button */
    ArtPlay,
    ArtEmulate,
} ArtKind;

typedef struct ArtView ArtView;

/* scan(ctx) is called when Scan is pressed on the failed screen. */
ArtView* art_view_alloc(void (*scan)(void* ctx), void* ctx);
View* art_view_get_view(ArtView* a);
void art_view_free(ArtView* a);
bool art_view_shown(const ArtView* a);

/* Loads the picture and starts it; the one before is freed first. Without the file or the memory for
 * it, the screen has its text only. Reads the SD card: call it before anything time-critical.
 * Leaving the view frees the picture too. */
void art_view_show(ArtView* a, ArtKind kind);

/* The text that changes. name: a character or saved chip, or NULL if it has none; character: name is
 * a character's ("Playing Jar Jar chip..."), not a name typed for a saved chip ("Playing Chip_5..."). */
void art_view_playing(ArtView* a, const char* name, bool character, uint32_t phrase, uint32_t count);
void art_view_emulating(ArtView* a, const char* name);

/* Moves for ms milliseconds (0: without end), then holds its frame. Drawing must not coincide with a
 * chip read: both reconfigure pins of the same GPIO ports, and it upsets the slots' timing. */
void art_view_run(ArtView* a, uint32_t ms);
void art_view_hold(ArtView* a);
/* While held: one frame on. */
void art_view_step(ArtView* a);
