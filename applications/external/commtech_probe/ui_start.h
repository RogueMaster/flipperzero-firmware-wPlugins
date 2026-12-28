/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* The opening splash (a podrace, then the title) and the start screen (pick a mode). */
#include <gui/view.h>

typedef enum {
    StartToy, /* one phrase per scan, like the toy */
    StartAll, /* every phrase on the chip */
    StartReplay, /* shown once a chip has been read */
    StartSaved, /* the list of saved chips */
    StartSettings,
} StartItem;

/* done(ctx) is called from a timer when the splash ends or a key skips it. */
typedef struct Splash Splash;
Splash* splash_alloc(void (*done)(void* ctx), void* ctx);
View* splash_get_view(Splash* s);
void splash_free(Splash* s);

typedef struct Start Start;
Start* start_alloc(void (*select)(void* ctx, StartItem item), void* ctx);
View* start_get_view(Start* s);
void start_free(Start* s);
/* has_chip shows "Play again"; mode (0 all, 1 toy) puts the cursor on the last used mode. */
void start_set(Start* s, bool has_chip, uint8_t mode);
