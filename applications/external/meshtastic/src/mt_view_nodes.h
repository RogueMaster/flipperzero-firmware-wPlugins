// Nodes: everyone the radio knows, our own radio first, then the most recently heard.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewNodes MtViewNodes;

// OK on a node. Called on the GUI thread.
typedef void (*MtViewNodesSelectCallback)(void* context, uint32_t node_num);

MtViewNodes* mt_view_nodes_alloc(MtModel* model);
void mt_view_nodes_free(MtViewNodes* view);
View* mt_view_nodes_get_view(MtViewNodes* view);
void mt_view_nodes_set_select_callback(
    MtViewNodes* view,
    MtViewNodesSelectCallback callback,
    void* context);

// A held OK: add a contact (from an NFC tag). Called on the GUI thread.
typedef void (*MtViewNodesAddCallback)(void* context);
void mt_view_nodes_set_add_callback(
    MtViewNodes* view,
    MtViewNodesAddCallback callback,
    void* context);

// Puts the cursor on a node (the node detail moved on to it).
void mt_view_nodes_select(MtViewNodes* view, uint32_t node_num);

// Left and Right page between the top-level screens.
void mt_view_nodes_set_page_callback(MtViewNodes* view, MtViewPageCallback callback, void* context);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_nodes_update(MtViewNodes* view);
