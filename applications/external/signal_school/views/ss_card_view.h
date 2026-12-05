#pragma once

#include <gui/view.h>

#include "../core/ss_types.h"
#include "../ss_events.h"

/* Explains one capture in layers: Up/Down moves between them, Left/Right moves
 * within one. The view owns the layer, page, scroll position and capture. */
typedef struct SsCardView SsCardView;
typedef void (*SsCardViewCallback)(SsEvent event, void* context);

SsCardView* ss_card_view_alloc(SsCardViewCallback callback, void* context);
void ss_card_view_free(SsCardView* card_view);
View* ss_card_view_get_view(SsCardView* card_view);

/* Goes back to the Summary layer. */
void ss_card_view_show_summary(SsCardView* card_view);

/* Shows a new capture. marked is the capture to compare with, or NULL. When both
 * use the same protocol the card jumps to Compare; otherwise the layer stays. */
void ss_card_view_set_capture(
    SsCardView* card_view,
    const SsCapture* capture,
    const SsCapture* marked);

/* Marks or unmarks the capture on screen. Returns true, and copies the capture
 * to marked, when it is now the marked one. */
bool ss_card_view_toggle_mark(SsCardView* card_view, SsCapture* marked);
