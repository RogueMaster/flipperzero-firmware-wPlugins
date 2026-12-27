// Connect: the connected radio's own stats (the Wio dashboard's Radio page, under the iOS app's name).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewConnect MtViewConnect;

MtViewConnect* mt_view_connect_alloc(MtModel* model);
void mt_view_connect_free(MtViewConnect* view);
View* mt_view_connect_get_view(MtViewConnect* view);

// OK: the settings. Called on the GUI thread.
typedef void (*MtViewConnectOkCallback)(void* context);
// OK when there are new messages: read them (with the OK callback's context).
void mt_view_connect_set_read_callback(MtViewConnect* view, MtViewConnectOkCallback callback);

void mt_view_connect_set_ok_callback(
    MtViewConnect* view,
    MtViewConnectOkCallback callback,
    void* context);

// Left and Right page between the top-level screens.
void mt_view_connect_set_page_callback(
    MtViewConnect* view,
    MtViewPageCallback callback,
    void* context);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_connect_update(MtViewConnect* view);
