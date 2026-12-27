// Share: this radio's contact link, or the link of its channels, put on an NFC tag held to
// the Flipper (after an OK: it replaces what the tag had). Right switches to the Flipper
// being the tag itself, for a phone to read, then to a QR code for a phone with no NFC,
// and back. A channel link carries the
// channels' keys: whoever reads the tag can join them.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewShare MtViewShare;

MtViewShare* mt_view_share_alloc(MtModel* model);
void mt_view_share_free(MtViewShare* view);
View* mt_view_share_get_view(MtViewShare* view);

// What the screen shares when it is next shown, and the view Back then returns to.
void mt_view_share_set_what(MtViewShare* view, bool channels, uint32_t back_view);
uint32_t mt_view_share_get_back_view(MtViewShare* view);

// Redraw (Chirpy's frames). Safe to call from any thread.
void mt_view_share_update(MtViewShare* view);
