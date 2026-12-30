#pragma once

#include "magic_draw.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

// Shows one MagicModel at a time and turns the keys it draws into events. Up and Down move through a
// list or a text without one, and Back is left to the navigation callback.

// A picked list item is its id instead, so an id has to stay below these.
typedef enum {
    MagicViewEventLeft = 90,
    MagicViewEventOk,
    MagicViewEventRight,
    MagicViewEventHeld, // the bar of a hold is full
} MagicViewEvent;

// The event comes tagged with the screen it belongs to, see magic_view_take_event. The callback runs on
// the view dispatcher's thread or, for MagicViewEventHeld, on the timer's.
typedef void (*MagicViewCallback)(void* context, uint32_t event);

typedef struct MagicView MagicView;

MagicView* magic_view_alloc(MagicViewCallback callback, void* context);

void magic_view_free(MagicView* instance);

View* magic_view_get_view(MagicView* instance);

/** Turns the callback's event into a MagicViewEvent or an item's id. False when the screen it was
 *  pressed on is gone: an event waits in a queue, and by its turn another screen can be up, where the
 *  same key means something else. An app's own events pass as they are, they have to stay below 256. */
bool magic_view_take_event(MagicView* instance, uint32_t* event);

/** Starts a new screen: the model comes back locked and empty but for these, so fill it in and call
 *  magic_view_commit without delay. info may be NULL. */
MagicModel*
    magic_view_open(MagicView* instance, MagicScreen screen, const char* title, const char* info);

/** The model of the screen that is shown, to change a number on it. Ends with magic_view_commit. */
MagicModel* magic_view_lock(MagicView* instance);

/** Changes the count on a MagicScreenProgress. Draws only when it differs from the one that is shown. */
void magic_view_set_progress(MagicView* instance, uint16_t done, uint16_t total);

/** The screen that is shown, or that was shown last. */
MagicScreen magic_view_get_screen(MagicView* instance);

/** The lines of a MagicScreenText, for between open and commit. */
FuriString* magic_view_get_text(MagicView* instance);

void magic_view_commit(MagicView* instance);

#ifdef __cplusplus
}
#endif
