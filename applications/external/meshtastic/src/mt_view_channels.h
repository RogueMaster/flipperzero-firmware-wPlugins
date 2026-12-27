// Channels: the radio's channels, and joining or sharing them by NFC.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewChannels MtViewChannels;

// OK on one of the two rows above the channels. Called on the GUI thread.
typedef void (*MtViewChannelsActionCallback)(void* context);

MtViewChannels* mt_view_channels_alloc(MtModel* model);
void mt_view_channels_free(MtViewChannels* view);
View* mt_view_channels_get_view(MtViewChannels* view);

// "+ Join by NFC", "Share by NFC" and "Band noise scan".
void mt_view_channels_set_scan_callback(
    MtViewChannels* view,
    MtViewChannelsActionCallback callback,
    void* context);
void mt_view_channels_set_join_callback(
    MtViewChannels* view,
    MtViewChannelsActionCallback callback,
    void* context);
void mt_view_channels_set_share_callback(
    MtViewChannels* view,
    MtViewChannelsActionCallback callback,
    void* context);
// OK on a channel: a message to it.
void mt_view_channels_set_compose_callback(
    MtViewChannels* view,
    MtViewComposeCallback callback,
    void* context);
// Left and Right page between the top-level screens.
void mt_view_channels_set_page_callback(
    MtViewChannels* view,
    MtViewPageCallback callback,
    void* context);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_channels_update(MtViewChannels* view);

// The row the cursor is on, to put it back there when the page is made again.
uint16_t mt_view_channels_get_cursor(MtViewChannels* view);
void mt_view_channels_set_cursor(MtViewChannels* view, uint16_t cursor);
