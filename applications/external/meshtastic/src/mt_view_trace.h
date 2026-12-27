// Route: a traceroute to one node. Who relayed the request on its way there and the
// answer on its way back, with how well each was heard.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewTrace MtViewTrace;

MtViewTrace* mt_view_trace_alloc(MtModel* model);
void mt_view_trace_free(MtViewTrace* view);
View* mt_view_trace_get_view(MtViewTrace* view);

// Back to the top of the list: a new traceroute was asked for.
void mt_view_trace_reset(MtViewTrace* view);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_trace_update(MtViewTrace* view);
