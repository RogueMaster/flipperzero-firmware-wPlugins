#pragma once

#include <gui/view.h>

#include "../core/irs_types.h"
#include "../irs_events.h"

/* The Listen screen: what to do, and the last signal heard. OK reopens its card. */
typedef struct IrsLiveView IrsLiveView;
typedef void (*IrsLiveViewCallback)(IrsEvent event, void* context);

IrsLiveView* irs_live_view_alloc(IrsLiveViewCallback callback, void* context);
void irs_live_view_free(IrsLiveView* live_view);
View* irs_live_view_get_view(IrsLiveView* live_view);

/* The last signal heard, or NULL when nothing was heard yet. Copies what it shows. */
void irs_live_view_set_last(IrsLiveView* live_view, const IrsCapture* capture);
