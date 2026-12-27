// Add contact: hold an NFC tag with a Meshtastic contact link to the Flipper, see who it
// is, and OK gives the contact to the radio.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_contact.h"
#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewScan MtViewScan;

// OK on a contact that was read. Called on the GUI thread.
typedef void (*MtViewScanAddCallback)(void* context, const MtContact* contact);

MtViewScan* mt_view_scan_alloc(MtModel* model);
void mt_view_scan_free(MtViewScan* view);
View* mt_view_scan_get_view(MtViewScan* view);
void mt_view_scan_set_add_callback(MtViewScan* view, MtViewScanAddCallback callback, void* context);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_scan_update(MtViewScan* view);
