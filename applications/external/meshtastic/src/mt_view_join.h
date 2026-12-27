// Join channels: hold an NFC tag with a Meshtastic channel link to the Flipper, see what
// is in it, and add its channels to the radio or (after a second OK) replace the radio's.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_channels.h"
#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewJoin MtViewJoin;

// A plan was confirmed: write it to the radio. Called on the GUI thread; returns whether
// it is on its way.
typedef bool (*MtViewJoinApplyCallback)(void* context, const MtChannelPlan* plan);

MtViewJoin* mt_view_join_alloc(MtModel* model);
void mt_view_join_free(MtViewJoin* view);
View* mt_view_join_get_view(MtViewJoin* view);
void mt_view_join_set_apply_callback(
    MtViewJoin* view,
    MtViewJoinApplyCallback callback,
    void* context);

// Redraw (Chirpy's frames). Safe to call from any thread.
void mt_view_join_update(MtViewJoin* view);
