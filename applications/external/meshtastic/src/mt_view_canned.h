// Compose: pick one of the radio's ready-made (canned) messages and send it, to a channel
// or to one node. The first row asks for the keyboard instead, to type one.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewCanned MtViewCanned;

// OK on a message: send text to `to` (MT_BROADCAST = everyone on the channel).
// Called on the GUI thread.
typedef void (
    *MtViewCannedSendCallback)(void* context, uint32_t to, uint8_t channel, const char* text);

// OK on the first row, "Type a message...": the app shows the keyboard for a message to
// `to`. Called on the GUI thread.
typedef void (*MtViewCannedTypeCallback)(void* context, uint32_t to, uint8_t channel);

MtViewCanned* mt_view_canned_alloc(MtModel* model);
void mt_view_canned_free(MtViewCanned* view);
View* mt_view_canned_get_view(MtViewCanned* view);
void mt_view_canned_set_send_callback(
    MtViewCanned* view,
    MtViewCannedSendCallback callback,
    void* context);

// OK on the second row, "Key in Morse...": the app shows the Morse keyer for a message
// to `to`. Called on the GUI thread.
// Whether the "Key in Morse..." row is there (off until the setting is on).
void mt_view_canned_set_morse_enabled(MtViewCanned* view, bool enabled);

void mt_view_canned_set_morse_callback(
    MtViewCanned* view,
    MtViewCannedTypeCallback callback,
    void* context);

void mt_view_canned_set_type_callback(
    MtViewCanned* view,
    MtViewCannedTypeCallback callback,
    void* context);

// Who the next pick goes to, and the view Back returns to.
void mt_view_canned_set_target(
    MtViewCanned* view,
    uint32_t to,
    uint8_t channel,
    uint32_t back_view);
uint32_t mt_view_canned_get_back_view(MtViewCanned* view);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_canned_update(MtViewCanned* view);
