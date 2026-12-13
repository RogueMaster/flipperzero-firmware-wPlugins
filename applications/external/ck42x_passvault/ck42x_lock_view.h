#pragma once

#include <gui/view.h>
#include <stdbool.h>
#include <stdint.h>

#include "ck42x_combo.h"

/*
 * The combo dial: a padlock you open with taps and holds on the D-pad.
 *
 * Every key press clicks at a pitch set by how many moves are in, not by which
 * key, so the sound leaks nothing the dots do not show. Taps and holds are told
 * apart by feel only (one tick vs a double thunk), never by sound.
 *
 * Unlock and Confirm know the move count and submit on the last move.
 * Set has no count yet: hold Back to set the combo once it has 8+ moves.
 * Back taps undo a move; with nothing entered, Back leaves.
 */

typedef enum {
    CkLockModeUnlock = 0,
    CkLockModeSet,
    CkLockModeConfirm,
} CkLockMode;

typedef enum {
    CkLockEventSubmit = 0,
    CkLockEventExit,
} CkLockEvent;

typedef void (*CkLockViewCallback)(CkLockEvent event, void* context);

typedef struct CkLockView CkLockView;

CkLockView* ck_lock_view_alloc(void);
void ck_lock_view_free(CkLockView* lock);
View* ck_lock_view_get_view(CkLockView* lock);
void ck_lock_view_set_callback(CkLockView* lock, CkLockViewCallback callback, void* context);

/* Clears the moves; target is the move count to auto-submit on (0 = Set mode). */
void ck_lock_view_reset(CkLockView* lock, CkLockMode mode, uint8_t target, const char* header);

/* Copies the entered moves out and wipes them from the view. */
void ck_lock_view_take(CkLockView* lock, char* out, size_t out_size);

/* Input is refused until this tick; 0 clears the cool-off. */
void ck_lock_view_set_cooloff(CkLockView* lock, uint32_t until_tick);

/* Blocking animations, run on the app thread while the GUI thread draws. */
void ck_lock_view_spin(CkLockView* lock);
void ck_lock_view_open(CkLockView* lock);
void ck_lock_view_fail(CkLockView* lock, const char* header);
void ck_lock_view_close(CkLockView* lock);
void ck_lock_view_chime(CkLockView* lock);
