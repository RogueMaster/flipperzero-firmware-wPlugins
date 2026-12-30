/**
 * @file paxton_view.h
 * @brief The view for every screen in paxton_draw.h. Keys arrive as custom events.
 */
#pragma once

#include <gui/view.h>
#include <gui/view_dispatcher.h>

#include "paxton_draw.h"

// Submenu indices travel the same way, so these stay above them
typedef enum {
    PaxtonEventLeft = 100,
    PaxtonEventOk,
    PaxtonEventRight,
    PaxtonEventUp,
    PaxtonEventDown,
    PaxtonEventNameDone,
} PaxtonEvent;

typedef struct PaxtonView PaxtonView;

PaxtonView* paxton_view_alloc(ViewDispatcher* view_dispatcher);

void paxton_view_free(PaxtonView* paxton_view);

View* paxton_view_get_view(PaxtonView* paxton_view);

/** Copies the screen. */
void paxton_view_set(PaxtonView* paxton_view, const PaxtonScreen* screen);
