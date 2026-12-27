// Message: one text message in full. Up and Down scroll a long one;
// Left and Right go to the newer and the older message; OK replies.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewMessage MtViewMessage;

MtViewMessage* mt_view_message_alloc(MtModel* model);
void mt_view_message_free(MtViewMessage* view);
View* mt_view_message_get_view(MtViewMessage* view);

// OK: reply with a canned message, on the channel it was said on, or to the node that
// sent it directly.
void mt_view_message_set_compose_callback(
    MtViewMessage* view,
    MtViewComposeCallback callback,
    void* context);

// Which message to show.
void mt_view_message_set_message(MtViewMessage* view, uint32_t message_seq);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_message_update(MtViewMessage* view);
