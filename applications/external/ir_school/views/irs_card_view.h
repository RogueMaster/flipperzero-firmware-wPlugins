#pragma once

#include <gui/view.h>

#include "../core/irs_types.h"
#include "../irs_events.h"

/* Explains one capture in layers: Up/Down moves between them, Left/Right moves
 * within one, OK marks the capture for comparing. The view owns the layer, page,
 * scroll position and its own copy of the capture. */
typedef struct IrsCardView IrsCardView;
typedef void (*IrsCardViewCallback)(IrsEvent event, void* context);

IrsCardView* irs_card_view_alloc(IrsCardViewCallback callback, void* context);
void irs_card_view_free(IrsCardView* card_view);
View* irs_card_view_get_view(IrsCardView* card_view);

/* Goes back to the Summary layer. */
void irs_card_view_show_summary(IrsCardView* card_view);

/* Shows a new press. marked is the capture to compare with, or NULL. When both
 * use the same protocol the card jumps to Compare; otherwise the layer stays. */
void irs_card_view_set_capture(
    IrsCardView* card_view,
    const IrsCapture* capture,
    const IrsCapture* marked);

/* The press on screen got repeats or its full pulses: keeps layer and scroll. */
void irs_card_view_update_capture(IrsCardView* card_view, const IrsCapture* capture);

/* Marks or unmarks the capture on screen. Returns true, and copies the capture
 * to marked, when it is now the marked one. */
bool irs_card_view_toggle_mark(IrsCardView* card_view, IrsCapture* marked);
