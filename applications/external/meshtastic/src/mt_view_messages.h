// Messages: the text messages the radio passed on, the newest first.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewMessages MtViewMessages;

// OK on a message. Called on the GUI thread.
typedef void (*MtViewMessagesSelectCallback)(void* context, uint32_t message_seq);

MtViewMessages* mt_view_messages_alloc(MtModel* model);
void mt_view_messages_free(MtViewMessages* view);
View* mt_view_messages_get_view(MtViewMessages* view);
void mt_view_messages_set_select_callback(
    MtViewMessages* view,
    MtViewMessagesSelectCallback callback,
    void* context);
// Left and Right page between the top-level screens.
void mt_view_messages_set_page_callback(
    MtViewMessages* view,
    MtViewPageCallback callback,
    void* context);

// Hold OK: a new message to everyone on the primary channel.
void mt_view_messages_set_compose_callback(
    MtViewMessages* view,
    MtViewComposeCallback callback,
    void* context);

// Put the cursor back on the newest message (after sending one).
void mt_view_messages_show_newest(MtViewMessages* view);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_messages_update(MtViewMessages* view);
